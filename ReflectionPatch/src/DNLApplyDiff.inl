// DNLApplyDiff.inl — A4: aplica la diferencia de reflexión 2018 (DevKit) -> 2019 (juego final) leída de
// Game\Plugins\DNLReflectionPatch\Data\diff_2018_2019.tsv:
//   NEWCLASS <clase> <padre> <tamaño>            -> clase nativa nueva en /Script/DNL (constructor del padre reutilizado)
//   PROP <clase> <nombre> <tipo> <offset> <ref> <tipoInterno> <refInterna>
// Las propiedades se colocan al final de la jerarquía de cada clase (no en el offset 2019: la memoria de este editor es otra);
// los Blueprints cocinados se enlazan por nombre y tipo, así que el offset no importa fuera del editor.
// Se incluye desde DNLReflectionPatch.cpp (usa sus declaraciones y utilidades).

static const wchar_t* kDiffPath = L"..\\..\\..\\Game\\Plugins\\DNLReflectionPatch\\Data\\diff_2018_2019.tsv";

// ---------------- Lectura del TSV ----------------
struct DiffRow { int kind; /*0=NEWCLASS 1=PROP*/ wchar_t* f[12]; int nf; };
static DiffRow* gRows = nullptr; static int gNumRows = 0;
static bool ReadDiff() {
    FILE* f = nullptr; _wfopen_s(&f, kDiffPath, L"r, ccs=UTF-8");
    if (!f) { fwprintf(gLog, L"[A4] No se encuentra %ls\n", kDiffPath); return false; }
    int cap = 1024; gRows = (DiffRow*)calloc(cap, sizeof(DiffRow));
    static wchar_t line[8192];
    while (fgetws(line, 8192, f)) {
        size_t n = wcslen(line); while (n && (line[n - 1] == L'\n' || line[n - 1] == L'\r')) line[--n] = 0;
        if (!n || line[0] == L'#') continue;
        DiffRow r = {}; wchar_t* ctx = nullptr; wchar_t* dup = _wcsdup(line);
        // separar por tabuladores conservando campos vacíos
        wchar_t* p = dup; r.nf = 0;
        while (p && r.nf < 12) { wchar_t* t = wcschr(p, L'\t'); if (t) *t = 0; r.f[r.nf++] = p; p = t ? t + 1 : nullptr; }
        (void)ctx;
        if (!wcscmp(r.f[0], L"NEWCLASS") && r.nf >= 3) r.kind = 0;
        else if (!wcscmp(r.f[0], L"PROP") && r.nf >= 8) r.kind = 1;
        else if (!wcscmp(r.f[0], L"STRUCT") && r.nf >= 5) r.kind = 2;
        else if (!wcscmp(r.f[0], L"SPROP") && r.nf >= 7) r.kind = 3;
        else if (!wcscmp(r.f[0], L"ENUM") && r.nf >= 4) r.kind = 4;
        else if (!wcscmp(r.f[0], L"FUNC") && r.nf >= 4) r.kind = 5;
        else if (!wcscmp(r.f[0], L"FPARM") && r.nf >= 9) r.kind = 6;
        else if (!wcscmp(r.f[0], L"FREPL") && r.nf >= 4) r.kind = 7;
        else if (!wcscmp(r.f[0], L"FADD") && r.nf >= 3) r.kind = 8;
        else if (!wcscmp(r.f[0], L"FMETA") && r.nf >= 5) r.kind = 9;
        else { free(dup); continue; }
        if (gNumRows == cap) { cap *= 2; gRows = (DiffRow*)realloc(gRows, cap * sizeof(DiffRow)); }
        gRows[gNumRows++] = r;
    }
    fclose(f);
    return gNumRows > 0;
}

// ---------------- Búsquedas ----------------
static UClass* gScriptStructClass = nullptr; static UClass* gEnumClass = nullptr;
static UClass* FindDNLClass(const wchar_t* n) {
    wchar_t path[256]; swprintf(path, 256, L"/Script/DNL.%ls", n);
    return reinterpret_cast<UClass*>(StaticFindObject(UClass::StaticClass(), nullptr, path, false));
}
static UClass* FindPkgClass(const wchar_t* pkg, const wchar_t* n) {
    wchar_t path[256]; swprintf(path, 256, L"%ls.%ls", pkg, n);
    return reinterpret_cast<UClass*>(StaticFindObject(UClass::StaticClass(), nullptr, path, false));
}
static void SetObjClass(UObject* o, UClass* c) { reinterpret_cast<UObjectBase*>(o)->SetClass(c); }   // desindexa, cambia y reindexa
static UClass* FindAnyClass(const wchar_t* n) { if (UClass* c = FindDNLClass(n)) return c; return FindClass(n); }
static UScriptStruct* FindStruct(const wchar_t* n) { return gScriptStructClass ? reinterpret_cast<UScriptStruct*>(StaticFindObject(gScriptStructClass, ANY_PACKAGE, n, false)) : nullptr; }
static UEnum* FindEnum(const wchar_t* n) { return gEnumClass ? reinterpret_cast<UEnum*>(StaticFindObject(gEnumClass, ANY_PACKAGE, n, false)) : nullptr; }
static bool IsDash(const wchar_t* s) { return !s || !*s || !wcscmp(s, L"-"); }
static bool EndsWith(const wchar_t* s, const wchar_t* suf) { size_t a = wcslen(s), b = wcslen(suf); return a >= b && !_wcsicmp(s + a - b, suf); }
static UClass* SuperOf(UClass* c) { return reinterpret_cast<UClass*>(S(c)->GetSuperStruct()); }
static int Depth(UClass* c) { int d = 0; for (UStruct* t = S(c); t; t = t->GetSuperStruct()) ++d; return d; }
static UObject*& CDOField(UClass* c) { return *reinterpret_cast<UObject**>(reinterpret_cast<char*>(c) + kUClass_CDO); }

// ---------------- Tipos ----------------
enum PKind { K_None, K_Bool, K_Byte, K_Int8, K_Int16, K_UInt16, K_Int, K_UInt32, K_Float, K_Int64, K_UInt64, K_Double, K_Name, K_Str, K_Array, K_Object, K_Class, K_Weak, K_Struct, K_Delegate };
struct Lay { PKind k = K_None; int size = 0, align = 1; uint64_t flags = 0; UClass* cls = nullptr; UScriptStruct* st = nullptr; UEnum* en = nullptr; bool heur = false; };
static const uint64_t CPF_EditOnly = 0x1ull;
static const uint64_t CPF_ZeroCtor = 0x200ull;
static const uint64_t CPF_PODbits  = 0x200ull | 0x40000000ull;

// Resuelve tipo + referencia. Devuelve false (con motivo) si no se puede crear con seguridad.
static bool Resolve(const wchar_t* type, const wchar_t* ref, const wchar_t* name, Lay& L, const wchar_t*& why) {
    struct Simple { const wchar_t* t; PKind k; int size, align; bool bp; };
    static const Simple simple[] = {
        { L"BoolProperty", K_Bool, 1, 1, true }, { L"Int8Property", K_Int8, 1, 1, false }, { L"Int16Property", K_Int16, 2, 2, false },
        { L"UInt16Property", K_UInt16, 2, 2, false }, { L"IntProperty", K_Int, 4, 4, true }, { L"UInt32Property", K_UInt32, 4, 4, false },
        { L"FloatProperty", K_Float, 4, 4, true }, { L"Int64Property", K_Int64, 8, 8, false }, { L"UInt64Property", K_UInt64, 8, 8, false },
        { L"DoubleProperty", K_Double, 8, 8, false }, { L"NameProperty", K_Name, 12, 4, true } };
    for (auto& s : simple) if (!wcscmp(type, s.t)) { L.k = s.k; L.size = s.size; L.align = s.align; L.flags = (s.bp ? CPF_EditBP : CPF_EditOnly) | CPF_PODbits; return true; }
    if (!wcscmp(type, L"ByteProperty")) { L.k = K_Byte; L.size = 1; L.align = 1; L.flags = CPF_EditBP | CPF_PODbits; L.en = IsDash(ref) ? nullptr : FindEnum(ref); return true; }
    if (!wcscmp(type, L"StrProperty")) { L.k = K_Str; L.size = 16; L.align = 8; L.flags = CPF_EditBP | CPF_ZeroCtor; return true; }
    if (!wcscmp(type, L"ArrayProperty")) { L.k = K_Array; L.size = 16; L.align = 8; L.flags = CPF_EditBP | CPF_ZeroCtor; return true; }
    if (!wcscmp(type, L"ObjectProperty") || !wcscmp(type, L"WeakObjectProperty")) {
        bool weak = type[0] == L'W';
        L.k = weak ? K_Weak : K_Object; L.size = 8; L.align = weak ? 4 : 8; L.flags = CPF_EditBP | CPF_ZeroCtor;
        L.cls = IsDash(ref) || !wcscmp(ref, L"Class") ? nullptr : FindAnyClass(ref);
        if (!L.cls) { L.cls = UObject::StaticClass(); L.heur = !IsDash(ref); }
        return true;
    }
    if (!wcscmp(type, L"ClassProperty")) {
        L.k = K_Class; L.size = 8; L.align = 8; L.flags = CPF_EditBP | CPF_ZeroCtor;
        L.cls = IsDash(ref) || !wcscmp(ref, L"Class") ? nullptr : FindAnyClass(ref);   // metaclase
        if (!L.cls) { L.cls = UObject::StaticClass(); L.heur = !IsDash(ref) && wcscmp(ref, L"Class"); }
        return true;
    }
    if (!wcscmp(type, L"StructProperty")) {
        UScriptStruct* st = IsDash(ref) ? nullptr : FindStruct(ref);
        if (!st && IsDash(ref) && name) {   // referencia no extraída: deducir por el nombre (marcado en el informe)
            const wchar_t* guess = EndsWith(name, L"Color") ? L"LinearColor" : EndsWith(name, L"Icon") ? L"SlateBrush"
                                 : (EndsWith(name, L"Offset") || EndsWith(name, L"Loc")) ? L"Vector" : EndsWith(name, L"Rot") ? L"Rotator" : nullptr;
            if (guess) { st = FindStruct(guess); L.heur = st != nullptr; }
        }
        if (!st) { why = IsDash(ref) ? L"struct sin identificar" : L"struct que no existe en el DevKit 2018"; return false; }
        L.k = K_Struct; L.st = st; L.size = S(reinterpret_cast<UClass*>(st))->GetPropertiesSize();
        L.align = reinterpret_cast<const UStruct*>(st)->GetMinAlignment(); if (L.align < 4) L.align = 4; if (L.align > 16) L.align = 16;
        L.flags = CPF_EditBP;
        return L.size > 0 || (why = L"struct de tamano 0", false);
    }
    if (!wcscmp(type, L"DelegateProperty")) { L.k = K_Delegate; L.size = 20; L.align = 4; L.flags = CPF_EditBP; return true; }
    why = L"tipo no soportado"; return false;
}

// Parámetro delegado: misma firma que el parámetro Delegate de K2_SetTimerDelegate (FTimerDynamicDelegate).
static void* CreateDelegateParam(UObject* outer, const wchar_t* name, uint64_t fl) {
    typedef UObject* (*SCO)(UClass*, UObject*, FName, EObjectFlags, UObject*, bool, void*);
    SCO sco = reinterpret_cast<SCO>(GetProcAddress(GetModuleHandleW(L"UE4Editor-CoreUObject.dll"), "?StaticConstructObject@@YAPEAVUObject@@PEAVUClass@@PEAV1@VFName@@W4EObjectFlags@@1_NPEAUFObjectInstancingGraph@@@Z"));
    UClass* dc = FindClass(L"DelegateProperty"); UClass* lib = FindClass(L"KismetSystemLibrary");
    UObject* tf = lib ? StaticFindObject(UFunction::StaticClass(), reinterpret_cast<UObject*>(lib), L"K2_SetTimerDelegate", true) : nullptr;
    UObject* tp = tf ? StaticFindObject(dc, tf, L"Delegate", true) : nullptr;
    if (!sco || !dc || !tp) return nullptr;
    char* np = reinterpret_cast<char*>(sco(dc, outer, FName(name, FNAME_Add, true), RF_PropFlags, nullptr, false, nullptr));
    *reinterpret_cast<int32_t*>(np + 0x40) = 1; *reinterpret_cast<uint64_t*>(np + 0x48) = fl;              // ArrayDim, PropertyFlags
    // SignatureFunction: el único puntero a una UFunction detrás de los campos de UProperty
    for (int o = 0x78; o <= 0xD0; o += 8) {
        void* v = *reinterpret_cast<void**>(reinterpret_cast<char*>(tp) + o);
        if (!v || IsBadReadPtr(v, 0x40)) continue;
        UClass* vc = reinterpret_cast<const UObjectBase*>(v)->GetClass();
        if (!IsBadReadPtr(vc, 0x40) && S(vc)->IsChildOf(S(UFunction::StaticClass()))) { *reinterpret_cast<void**>(np + o) = v; break; }
    }
    *reinterpret_cast<void**>(np + 0x38) = *reinterpret_cast<void**>(reinterpret_cast<char*>(outer) + 0x48); // UField::Next = Children
    *reinterpret_cast<void**>(reinterpret_cast<char*>(outer) + 0x48) = np;                                   // UStruct::Children
    return np;
}

static void* CreateProp(UObject* outer, const wchar_t* name, const Lay& L, int32_t off, uint64_t fl) {
    if (L.k == K_Delegate) return CreateDelegateParam(outer, name, fl);
    FPostConstructInitializeProperties p; FName n(name, FNAME_Add, true);
    switch (L.k) {
    case K_Bool:   return new (outer, n, RF_PropFlags) UBoolProperty(p, EC_CppProperty, off, fl, 1u, 1u, true);
    case K_Byte:   return new (outer, n, RF_PropFlags) UByteProperty(p, EC_CppProperty, off, fl, L.en);
    case K_Int8:   return new (outer, n, RF_PropFlags) UInt8Property(p, EC_CppProperty, off, fl);
    case K_Int16:  return new (outer, n, RF_PropFlags) UInt16Property(p, EC_CppProperty, off, fl);
    case K_UInt16: return new (outer, n, RF_PropFlags) UUInt16Property(p, EC_CppProperty, off, fl);
    case K_Int:    return new (outer, n, RF_PropFlags) UIntProperty(p, EC_CppProperty, off, fl);
    case K_UInt32: return new (outer, n, RF_PropFlags) UUInt32Property(p, EC_CppProperty, off, fl);
    case K_Float:  return new (outer, n, RF_PropFlags) UFloatProperty(p, EC_CppProperty, off, fl);
    case K_Int64:  return new (outer, n, RF_PropFlags) UInt64Property(p, EC_CppProperty, off, fl);
    case K_UInt64: return new (outer, n, RF_PropFlags) UUInt64Property(p, EC_CppProperty, off, fl);
    case K_Double: return new (outer, n, RF_PropFlags) UDoubleProperty(p, EC_CppProperty, off, fl);
    case K_Name:   return new (outer, n, RF_PropFlags) UNameProperty(p, EC_CppProperty, off, fl);
    case K_Str:    return new (outer, n, RF_PropFlags) UStrProperty(p, EC_CppProperty, off, fl);
    case K_Array:  return new (outer, n, RF_PropFlags) UArrayProperty(p, EC_CppProperty, off, fl);
    case K_Object: return new (outer, n, RF_PropFlags) UObjectProperty(p, EC_CppProperty, off, fl, L.cls);
    case K_Class:  return new (outer, n, RF_PropFlags) UClassProperty(p, EC_CppProperty, off, fl, L.cls);
    case K_Weak:   return new (outer, n, RF_PropFlags) UWeakObjectProperty(p, EC_CppProperty, off, fl, L.cls);
    case K_Struct: return new (outer, n, RF_PropFlags) UStructProperty(p, EC_CppProperty, off, fl, L.st);
    default: return nullptr;
    }
}

// ---------------- Estado de la aplicación ----------------
struct CInfo { UClass* c; int depth; int oldSize; int newSize; bool isNew; bool affected; bool hasProps; };
static CInfo* gCI = nullptr; static int gNumCI = 0;
static CInfo* Info(UClass* c) { for (int i = 0; i < gNumCI; ++i) if (gCI[i].c == c) return &gCI[i]; return nullptr; }
struct StructInit { UClass* owner; void* prop; int32_t off; };
static StructInit gStructInits[512]; static int gNumStructInits = 0;
struct NewProp { UClass* owner; void* prop; int32_t off; const wchar_t* name; };
static NewProp gNewProps[1024]; static int gNumNewProps = 0;

// Crea una clase nativa nueva bajo su padre, con el constructor, flags heredables, cast flags y config del padre.
static UClass* CreateGenericClass(const wchar_t* name, UClass* parent, const wchar_t* pkg) {
    const char* pp = reinterpret_cast<const char*>(parent);
    ClassConstructorType ctor = *reinterpret_cast<ClassConstructorType const*>(pp + kUClass_Ctor);
    ClassAddReferencedObjectsType aro = *reinterpret_cast<ClassAddReferencedObjectsType const*>(pp + kUClass_ARO);
    if (!ctor || !aro) return nullptr;
    const FName* cfg = reinterpret_cast<const FName*>(pp + kUClass_ConfigName);
    FString cs = cfg->ToString(); const wchar_t* config = _wcsdup(cs.Data && cs.Data[0] ? cs.Data : L"Engine"); if (cs.Data) FMemory::Free(cs.Data);
    const wchar_t* nm = _wcsdup(name);
    void* mem = FMemory::Malloc(0x400, 16); FMemory::Memzero(mem, 0x400);
    UClass* cls = new (mem) UClass(EC_StaticConstructor, FName(nm, FNAME_Add, true), (uint32_t)S(parent)->GetPropertiesSize(),
                                   InheritedClassFlags(parent), CastFlagsOf(parent), config, RF_ClassFlags, ctor, aro);
    InitializePrivateStaticClass(parent, cls, UObject::StaticClass(), _wcsdup(pkg), nm);
    UObjectForceRegistration(reinterpret_cast<UObjectBase*>(cls));
    UField* f = reinterpret_cast<UField*>(cls);
    f->SetMetaData(L"BlueprintType", L"true");
    f->SetMetaData(L"IsBlueprintBase", L"true");
    f->SetMetaData(L"ToolTip", L"[DNL Reflection Patch] Clase del juego final (2019). Comportamiento solo en el juego.");
    cls->UClass::Bind();
    S(cls)->StaticLink(false);
    return cls;
}

// UEnum::Names: su desplazamiento en el editor no es el del juego final; se localiza buscando un TArray<FName> válido
// cuyo primer nombre empiece por "<Enum>::" (como el volcado de A3).
static TArray<FName, FDefaultAllocator>* EnumNamesOf(UEnum* e) {
    FString en = reinterpret_cast<const UObjectBaseUtility*>(e)->GetName();
    TArray<FName, FDefaultAllocator>* res = nullptr;
    for (int o = 0x30; o <= 0x80 && !res; o += 8) {
        auto* a = reinterpret_cast<TArray<FName, FDefaultAllocator>*>(reinterpret_cast<char*>(e) + o);
        if (!a->Data || a->Num <= 0 || a->Num > 512 || a->Max < a->Num || a->Max > 4096) continue;
        if (FMemory::GetAllocSize(a->Data) < (size_t)a->Num * sizeof(FName)) continue;
        FString n0 = a->Data[0].ToString();
        if (n0.Data && en.Data && wcsncmp(n0.Data, en.Data, wcslen(en.Data)) == 0) res = a;
        else if (n0.Data && !wcsstr(n0.Data, L"::") && a->Num >= 1) res = a;   // forma sin espacio de nombres
        if (n0.Data) FMemory::Free(n0.Data);
    }
    if (en.Data) FMemory::Free(en.Data);
    return res;
}

// ---------------- Funciones (UFunction) nuevas de 2019 ----------------
// Desplazamientos de UFunction en este editor (desensamblado de su constructor y de SetNativeFunc exportados).
static const int kUFunction_Flags = 0xA8, kUFunction_Func = 0xC0;
static const int kFFrame_Object = 0x18, kFFrame_Code = 0x20;        // FFrame::Step lee Code en +0x20
static const uint8_t EX_EndFunctionParms = 0x16;
struct FFrame { void Step(UObject* Context, void* const Result); };
// Thunk de las funciones nativas: su código solo existe en el juego. Si el editor llega a llamarlas (p. ej. desde un
// construction script), se evalúan y descartan los argumentos (como P_GET_*/P_FINISH) y se vuelve sin hacer nada:
// el intérprete de Blueprints sigue en el sitio correcto y el valor de retorno queda como estaba.
static void StubNative(UObject* self, FFrame& Stack, void* Result) {
    (void)self; (void)Result;
    uint8_t*& code = *reinterpret_cast<uint8_t**>(reinterpret_cast<char*>(&Stack) + kFFrame_Code);
    if (!code) return;                                                  // llamada por ProcessEvent: parámetros ya copiados
    UObject* ctx = *reinterpret_cast<UObject**>(reinterpret_cast<char*>(&Stack) + kFFrame_Object);
    alignas(16) static char scratch[4096];
    for (int guard = 0; *code != EX_EndFunctionParms && guard < 64; ++guard) { memset(scratch, 0, sizeof(scratch)); Stack.Step(ctx, scratch); }
    if (*code == EX_EndFunctionParms) ++code;                           // P_FINISH
}

// UGameplayStatics::BreakHitResult con la firma del juego final (17 parámetros). Acepta también el bytecode de los Blueprints del
// DevKit de 2018 (10 parámetros, otro orden): se distingue por el número de argumentos y se rellenan las salidas desde FHitResult.
static const int kFFrame_MostRecentAddr = 0x38;
static UObject* WeakGet(const void* weak) {
    typedef UObject* (*GetFn)(const void*, bool);
    static GetFn g = reinterpret_cast<GetFn>(GetProcAddress(GetModuleHandleW(L"UE4Editor-CoreUObject.dll"), "?Get@FWeakObjectPtr@@QEBAPEAVUObject@@_N@Z"));
    return g ? g(weak, false) : nullptr;
}
static void BreakHitResultThunk(UObject* self, FFrame& Stack, void* Result) {
    (void)self; (void)Result;
    uint8_t*& code = *reinterpret_cast<uint8_t**>(reinterpret_cast<char*>(&Stack) + kFFrame_Code);
    if (!code) return;
    UObject* ctx = *reinterpret_cast<UObject**>(reinterpret_cast<char*>(&Stack) + kFFrame_Object);
    uint8_t*& recent = *reinterpret_cast<uint8_t**>(reinterpret_cast<char*>(&Stack) + kFFrame_MostRecentAddr);
    alignas(16) char scratch[18][256]; void* a[18]; int n = 0;
    while (*code != EX_EndFunctionParms && n < 18) { memset(scratch[n], 0, 256); recent = nullptr; Stack.Step(ctx, scratch[n]); a[n] = recent ? (void*)recent : (void*)scratch[n]; ++n; }
    if (*code == EX_EndFunctionParms) ++code;
    if (n != 10 && n != 17) return;
    const char* h = reinterpret_cast<const char*>(a[0]);                 // FHitResult del DevKit
    const float* loc = reinterpret_cast<const float*>(h + 0x08), *nor = reinterpret_cast<const float*>(h + 0x14), *imp = reinterpret_cast<const float*>(h + 0x20),
               *inr = reinterpret_cast<const float*>(h + 0x2C), *ts = reinterpret_cast<const float*>(h + 0x38), *te = reinterpret_cast<const float*>(h + 0x44);
    auto V = [](void* d, const float* s) { memcpy(d, s, 12); };
    UObject* pm = WeakGet(h + 0x58), *ac = WeakGet(h + 0x60), *co = WeakGet(h + 0x68);
    if (n == 10) {                                                       // orden de 2018
        V(a[1], loc); V(a[2], nor); V(a[3], imp); V(a[4], inr); *(UObject**)a[5] = pm; *(UObject**)a[6] = ac; *(UObject**)a[7] = co;
        memcpy(a[8], h + 0x78, 12); *(int32_t*)a[9] = *(const int32_t*)(h + 0x54); return;
    }
    uint32_t bits = *reinterpret_cast<const uint32_t*>(h);
    float dx = loc[0] - ts[0], dy = loc[1] - ts[1], dz = loc[2] - ts[2];
    *(bool*)a[1] = (bits & 1) != 0; *(bool*)a[2] = (bits & 2) != 0; *(float*)a[3] = *(const float*)(h + 4); *(float*)a[4] = sqrtf(dx * dx + dy * dy + dz * dz);
    V(a[5], loc); V(a[6], imp); V(a[7], nor); V(a[8], inr); *(UObject**)a[9] = pm; *(UObject**)a[10] = ac; *(UObject**)a[11] = co;
    memcpy(a[12], h + 0x78, 12); *(int32_t*)a[13] = *(const int32_t*)(h + 0x54); *(int32_t*)a[14] = *(const int32_t*)(h + 0x84); V(a[15], ts); V(a[16], te);
}

// --- Funciones nativas con parámetros nuevos al final (FADD). El bytecode del juego final trae más argumentos que el de 2018; estos thunks
// aceptan los dos y llaman al código nativo del DevKit con los que este conoce.
static const int kFFrame_Node = 0x10, kFFrame_Locals = 0x28;
struct Raw12 { char b[12]; };
static int EvalArgs(FFrame& Stack, char (*scratch)[256], void** a, int maxN) {
    char* fr = reinterpret_cast<char*>(&Stack); uint8_t*& code = *reinterpret_cast<uint8_t**>(fr + kFFrame_Code); int n = 0;
    if (!code) {                                                         // llamada por ProcessEvent: parámetros ya en Locals
        char* locals = *reinterpret_cast<char**>(fr + kFFrame_Locals); char* fn = *reinterpret_cast<char**>(fr + kFFrame_Node);
        for (char* p = *reinterpret_cast<char**>(fn + 0x70); p && n < maxN; p = *reinterpret_cast<char**>(p + 0x68)) {
            uint64_t fl = *reinterpret_cast<uint64_t*>(p + 0x48); if (!(fl & 0x80) || (fl & 0x400)) continue;
            a[n++] = locals + reinterpret_cast<UProperty*>(p)->GetOffset_ForDebug();
        }
        return n;
    }
    UObject* ctx = *reinterpret_cast<UObject**>(fr + kFFrame_Object);
    while (*code != EX_EndFunctionParms && n < maxN) { memset(scratch[n], 0, 256); Stack.Step(ctx, scratch[n]); a[n] = scratch[n]; ++n; }
    if (*code == EX_EndFunctionParms) ++code;
    return n;
}
static void PlaySoundAttachedThunk(UObject* self, FFrame& Stack, void* Result) {
    (void)self; alignas(16) char sc[12][256]; void* a[12]; int n = EvalArgs(Stack, sc, a, 12); if (n < 10) return;
    typedef void* (*Fn)(void*, void*, Raw12, Raw12, int, bool, float, float, float, void*);
    static Fn f = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"UE4Editor-Engine.dll"), "?PlaySoundAttached@UGameplayStatics@@SAPEAVUAudioComponent@@PEAVUSoundBase@@PEAVUSceneComponent@@VFName@@VFVector@@W4Type@EAttachLocation@@_NMMMPEAVUSoundAttenuation@@@Z"));
    void* r = f ? f(*(void**)a[0], *(void**)a[1], *(Raw12*)a[2], *(Raw12*)a[3], (int)*(uint8_t*)a[4], *(bool*)a[5], *(float*)a[6], *(float*)a[7], *(float*)a[8], *(void**)a[9]) : nullptr;
    if (Result) *reinterpret_cast<void**>(Result) = r;
}
typedef void (*SetPositionFn)(UObject*, float, bool);
static SetPositionFn MatineeSetPosition() {
    static SetPositionFn f = reinterpret_cast<SetPositionFn>(GetProcAddress(GetModuleHandleW(L"UE4Editor-Engine.dll"), "?SetPosition@AMatineeActor@@QEAAXM_N@Z")); return f;
}
static void MatineeSetPositionThunk(UObject* self, FFrame& Stack, void* Result) {
    (void)Result; alignas(16) char sc[6][256]; void* a[6]; int n = EvalArgs(Stack, sc, a, 6);
    if (n >= 2 && MatineeSetPosition()) MatineeSetPosition()(self, *(float*)a[0], *(bool*)a[1]);
}
typedef void (*NativeFn)(UObject*, FFrame&, void*);
static NativeFn gOldMatineePlay = nullptr;
static void MatineePlayThunk(UObject* self, FFrame& Stack, void* Result) {
    alignas(16) char sc[4][256]; void* a[4]; int n = EvalArgs(Stack, sc, a, 4);
    if (n >= 2 && *(float*)a[0] >= 0.f && MatineeSetPosition()) MatineeSetPosition()(self, *(float*)a[0], *(bool*)a[1]);   // -1 = sin posición forzada
    uint8_t*& code = *reinterpret_cast<uint8_t**>(reinterpret_cast<char*>(&Stack) + kFFrame_Code);
    static uint8_t endParms = EX_EndFunctionParms; uint8_t* saved = code;
    if (saved) code = &endParms;                                         // el exec original solo espera el fin de parámetros
    if (gOldMatineePlay) gOldMatineePlay(self, Stack, Result);
    code = saved;
}

// Crea los parámetros de una función desde las filas FPARM (orden de registro del DNL.exe).
static int CreateFunctionParams(UFunction* fn, const wchar_t* cls, const wchar_t* func) {
    int made = 0;
    for (int j = 0; j < gNumRows; ++j) {
        DiffRow& m = gRows[j];
        if (m.kind != 6 || wcscmp(m.f[1], cls) || wcscmp(m.f[2], func)) continue;
        Lay L, IL; const wchar_t* why = nullptr;
        bool ok = Resolve(m.f[4], m.f[5], m.f[3], L, why);
        if (ok && L.k == K_Array) { ok = Resolve(m.f[7], m.f[8], m.f[3], IL, why); if (ok && (IL.k == K_Array || IL.k == K_Bool)) { ok = false; why = L"tipo interno no soportado"; } }
        if (!ok) { fwprintf(gLog, L"    - parametro omitido %ls.%ls(%ls %ls): %ls\n", cls, func, m.f[4], m.f[3], why); continue; }
        uint64_t pf = IsDash(m.f[6]) ? 0x80ull : wcstoull(m.f[6], nullptr, 16);
        void* p = CreateProp(reinterpret_cast<UObject*>(fn), m.f[3], L, 0, pf);
        if (p && L.k == K_Array) CreateProp(reinterpret_cast<UObject*>(p), m.f[3], IL, 0, IL.flags & ~(CPF_EditBP));
        if (p) ++made;
    }
    return made;
}

// Funciones que existen en el DevKit con otra firma: se rehacen sus parámetros sobre el mismo objeto UFunction (las referencias siguen
// siendo válidas) y se sustituye el código nativo.
static void ApplySignatureChanges() {
    typedef bool (*RenameFn)(UObject*, const wchar_t*, UObject*, uint32_t);
    RenameFn ren = reinterpret_cast<RenameFn>(GetProcAddress(GetModuleHandleW(L"UE4Editor-CoreUObject.dll"), "?Rename@UObject@@UEAA_NPEB_WPEAV1@I@Z"));
    typedef UObject* (*TransFn)(); TransFn trans = reinterpret_cast<TransFn>(GetProcAddress(GetModuleHandleW(L"UE4Editor-CoreUObject.dll"), "?GetTransientPackage@@YAPEAVUPackage@@XZ"));
    int done = 0;
    for (int i = 0; i < gNumRows; ++i) {
        DiffRow& r = gRows[i]; if (r.kind != 7) continue;
        UClass* cls = FindAnyClass(r.f[1]);
        UFunction* fn = cls ? reinterpret_cast<UFunction*>(StaticFindObject(UFunction::StaticClass(), reinterpret_cast<UObject*>(cls), r.f[2], true)) : nullptr;
        if (!fn || !ren || !trans) { fwprintf(gLog, L"    ! firma %ls.%ls: funcion no encontrada\n", r.f[1], r.f[2]); continue; }
        char* f = reinterpret_cast<char*>(fn); int idx = 0;
        for (char* c = *reinterpret_cast<char**>(f + 0x48); c; ) {             // UStruct::Children; UField::Next +0x38
            char* nx = *reinterpret_cast<char**>(c + 0x38); wchar_t nm[96]; swprintf(nm, 96, L"DNL2018_%ls_%d", r.f[2], idx++);
            ren(reinterpret_cast<UObject*>(c), nm, nullptr, 0x35u); *reinterpret_cast<char**>(c + 0x38) = nullptr; c = nx;
        }
        *reinterpret_cast<char**>(f + 0x48) = nullptr;
        int n = CreateFunctionParams(fn, r.f[1], r.f[2]);
        reinterpret_cast<UStruct*>(fn)->StaticLink(true);
        *reinterpret_cast<void**>(f + kUFunction_Func) = !wcscmp(r.f[2], L"BreakHitResult") ? reinterpret_cast<void*>(&BreakHitResultThunk) : reinterpret_cast<void*>(&StubNative);
        ++done; fwprintf(gLog, L"    Firma actualizada a la version final: %ls.%ls (%d parametros)\n", r.f[1], r.f[2], n);
    }
    fwprintf(gLog, L"    Firmas de funciones existentes actualizadas: %d\n", done);
}

// FADD: añade parámetros detrás de los existentes (antes del valor de retorno) sin tocar los demás: conservan tipos, enumerados y metadatos.
static void ApplyParamAdditions() {
    int done = 0, added = 0;
    for (int i = 0; i < gNumRows; ++i) {
        DiffRow& r = gRows[i]; if (r.kind != 8) continue;
        UClass* cls = FindAnyClass(r.f[1]);
        UFunction* fn = cls ? reinterpret_cast<UFunction*>(StaticFindObject(UFunction::StaticClass(), reinterpret_cast<UObject*>(cls), r.f[2], true)) : nullptr;
        if (!fn) { fwprintf(gLog, L"    ! parametros de %ls.%ls: funcion no encontrada\n", r.f[1], r.f[2]); continue; }
        char* f = reinterpret_cast<char*>(fn);
        for (int j = 0; j < gNumRows; ++j) {
            DiffRow& m = gRows[j];
            if (m.kind != 6 || wcscmp(m.f[1], r.f[1]) || wcscmp(m.f[2], r.f[2])) continue;
            Lay L; const wchar_t* why = nullptr;
            if (!Resolve(m.f[4], m.f[5], m.f[3], L, why)) { fwprintf(gLog, L"    - parametro omitido %ls.%ls: %ls\n", r.f[2], m.f[3], why); continue; }
            char* np = reinterpret_cast<char*>(CreateProp(reinterpret_cast<UObject*>(fn), m.f[3], L, 0, wcstoull(m.f[6], nullptr, 16))); if (!np) continue;
            *reinterpret_cast<char**>(f + 0x48) = *reinterpret_cast<char**>(np + 0x38);                          // se saca de la cabeza de Children
            char** link = reinterpret_cast<char**>(f + 0x48);
            while (*link && !(*reinterpret_cast<uint64_t*>(*link + 0x48) & 0x400)) link = reinterpret_cast<char**>(*link + 0x38);   // hasta el retorno
            *reinterpret_cast<char**>(np + 0x38) = *link; *link = np; ++added;
        }
        reinterpret_cast<UStruct*>(fn)->StaticLink(true);
        void** native = reinterpret_cast<void**>(f + kUFunction_Func);
        if (!wcscmp(r.f[2], L"PlaySoundAttached")) *native = reinterpret_cast<void*>(&PlaySoundAttachedThunk);
        else if (!wcscmp(r.f[2], L"SetPosition")) *native = reinterpret_cast<void*>(&MatineeSetPositionThunk);
        else if (!wcscmp(r.f[2], L"Play")) { gOldMatineePlay = reinterpret_cast<NativeFn>(*native); *native = reinterpret_cast<void*>(&MatineePlayThunk); }
        ++done; fwprintf(gLog, L"    Parametros del juego final anadidos a %ls.%ls\n", r.f[1], r.f[2]);
    }
    fwprintf(gLog, L"    Funciones ampliadas: %d (%d parametros nuevos)\n", done, added);
}
// FMETA: metadatos de función (valores por defecto de pines, DefaultToSelf...). Se aplica cuando ya existen todas las funciones.
static void ApplyFunctionMeta() {
    int n = 0;
    for (int i = 0; i < gNumRows; ++i) {
        DiffRow& r = gRows[i]; if (r.kind != 9) continue;
        UClass* cls = FindAnyClass(r.f[1]);
        UObject* fn = cls ? StaticFindObject(UFunction::StaticClass(), reinterpret_cast<UObject*>(cls), r.f[2], true) : nullptr;
        if (fn) { reinterpret_cast<UField*>(fn)->SetMetaData(r.f[3], r.f[4]); ++n; }
    }
    fwprintf(gLog, L"    Metadatos de funcion aplicados: %d\n", n);
}

static void ApplyFunctions() {
    ApplySignatureChanges();
    ApplyParamAdditions();
    UClass* funcClass = UFunction::StaticClass();
    int created = 0, existed = 0, failed = 0, params = 0, natives = 0, events = 0, flagMismatch = 0;
    for (int i = 0; i < gNumRows; ++i) {
        DiffRow& r = gRows[i]; if (r.kind != 5) continue;
        UClass* cls = FindAnyClass(r.f[1]);
        if (!cls) { ++failed; fwprintf(gLog, L"    ! funcion %ls.%ls: clase no encontrada\n", r.f[1], r.f[2]); continue; }
        if (StaticFindObject(funcClass, reinterpret_cast<UObject*>(cls), r.f[2], true)) { ++existed; continue; }
        uint32_t flags = IsDash(r.f[3]) ? 0x20000u : (uint32_t)wcstoul(r.f[3], nullptr, 16);
        // Firma completa o nada: una función con un parámetro de menos no coincidiría con la del juego.
        {
            bool all = true;
            for (int j = 0; j < gNumRows && all; ++j) {
                DiffRow& m = gRows[j];
                if (m.kind != 6 || wcscmp(m.f[1], r.f[1]) || wcscmp(m.f[2], r.f[2])) continue;
                Lay L, IL; const wchar_t* why = nullptr;
                bool ok = Resolve(m.f[4], m.f[5], m.f[3], L, why);
                if (ok && L.k == K_Array) { ok = Resolve(m.f[7], m.f[8], m.f[3], IL, why); if (ok && (IL.k == K_Array || IL.k == K_Bool)) { ok = false; why = L"tipo interno no soportado"; } }
                if (!ok) { all = false; fwprintf(gLog, L"    - funcion omitida %ls.%ls: parametro %ls (%ls %ls): %ls\n", r.f[1], r.f[2], m.f[3], m.f[4], m.f[5], why); }
            }
            if (!all) { ++failed; continue; }
        }
        UFunction* fn;
        { FPostConstructInitializeProperties p; fn = new (reinterpret_cast<UObject*>(cls), FName(_wcsdup(r.f[2]), FNAME_Add, true), RF_PropFlags) UFunction(p, nullptr, flags, 0xFFFF, 0); }
        if (*reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(fn) + kUFunction_Flags) != flags) ++flagMismatch;
        // Parámetros en el orden de registro del DNL.exe: AddCppProperty antepone, así quedan en el orden declarado (el del juego).
        params += CreateFunctionParams(fn, r.f[1], r.f[2]);
        reinterpret_cast<UStruct*>(fn)->StaticLink(true);                 // ParmsSize, NumParms, ReturnValueOffset
        if (flags & 0x400u) { *reinterpret_cast<void**>(reinterpret_cast<char*>(fn) + kUFunction_Func) = reinterpret_cast<void*>(&StubNative); ++natives; }
        else fn->UFunction::Bind();                                       // no nativa: ProcessInternal
        if (flags & 0x8000000u) ++events;
        UField* fld = reinterpret_cast<UField*>(fn);
        fld->SetMetaData(L"Category", kCategory);
        fld->SetMetaData(L"ToolTip", (flags & 0x8000000u) ? L"[DNL Reflection Patch] Evento de la version final (2019): implementalo en el Blueprint; el juego lo llama."
                                                          : L"[DNL Reflection Patch] Funcion de la version final (2019). En el editor no hace nada; solo tiene efecto en el juego.");
        S(cls)->LinkChild(fld);
        cls->AddFunctionToFunctionMap(fn);
        ++created;
    }
    fwprintf(gLog, L"    Funciones nuevas creadas: %d (%d parametros; nativas con thunk: %d; eventos Blueprint: %d), ya existian: %d, fallidas: %d%ls\n",
             created, params, natives, events, existed, failed, flagMismatch ? L"  [AVISO: FunctionFlags no coinciden en +0xA8]" : L"");
    // Comprobación: cada función se encuentra como hija de su clase.
    int found = 0, total = 0;
    for (int i = 0; i < gNumRows; ++i) if (gRows[i].kind == 5) { ++total; if (UClass* c = FindAnyClass(gRows[i].f[1])) if (StaticFindObject(funcClass, reinterpret_cast<UObject*>(c), gRows[i].f[2], true)) ++found; }
    fwprintf(gLog, L"    Funciones localizables por nombre en su clase: %d/%d\n", found, total);
    ApplyFunctionMeta();
    fflush(gLog);
}

// Enums nuevos de 2019 (filas ENUM: nombre, ECppForm, valores "Enum::Valor" separados por comas, incluido el _MAX).
// Si ya existe uno con ese nombre no se toca, pero se informa de los valores de 2019 que le falten.
static void ApplyEnums(UObject* dnlPackage) {
    int created = 0, existed = 0;
    for (int i = 0; i < gNumRows; ++i) {
        DiffRow& r = gRows[i]; if (r.kind != 4) continue;
        const wchar_t* name = r.f[1];
        // valores
        wchar_t* vals[256]; int nv = 0; wchar_t* buf = _wcsdup(r.f[3]);
        for (wchar_t* p = buf; p && *p && nv < 256;) { wchar_t* c = wcschr(p, L','); if (c) *c = 0; vals[nv++] = p; p = c ? c + 1 : nullptr; }
        if (UEnum* ex = FindEnum(name)) {
            ++existed; int miss = 0;
            // Valores que faltan: se comparan con la lista de nombres en memoria (consultar al enum por un valor inexistente
            // escribe un aviso de LogEnum).
            TArray<FName, FDefaultAllocator>* cur = EnumNamesOf(ex);
            for (int v = 0; v < nv; ++v) {
                bool found = false;
                if (cur) { FName n(vals[v], FNAME_Add, true); for (int k = 0; k < cur->Num && !found; ++k) found = cur->Data[k].ComparisonIndex == n.ComparisonIndex && cur->Data[k].Number == n.Number; }
                else found = true;   // sin lista localizable no se decide nada
                if (!found) { if (!miss++) fwprintf(gLog, L"    ! enum %ls ya existe; le faltan valores de 2019:", name); fwprintf(gLog, L" %ls", vals[v]); }
            }
            if (miss) {
                fwprintf(gLog, L"\n");
                // Ampliar solo si es seguro: los valores de 2018 (UEnum::Names en +0x40) ocupan la misma posición en la lista
                // de 2019, salvo las entradas *MAX finales, que se desplazan.
                TArray<FName, FDefaultAllocator>* old = EnumNamesOf(ex); TArray<FName, FDefaultAllocator> none = { nullptr, 0, 0 }; if (!old) old = &none;
                bool safe = old->Data && old->Num > 0 && old->Num <= nv && old->Num < 512;
                for (int k = 0; safe && k < old->Num; ++k) {
                    FString on = old->Data[k].ToString();
                    bool isMax = on.Data && wcsstr(on.Data, L"MAX");
                    if (!isMax && (!on.Data || wcscmp(on.Data, vals[k]))) safe = false;
                    if (on.Data) FMemory::Free(on.Data);
                }
                if (safe) {
                    TArray<FName, FDefaultAllocator> names = { reinterpret_cast<FName*>(FMemory::Malloc(sizeof(FName) * nv, 8)), nv, nv };
                    for (int v = 0; v < nv; ++v) { FName n(vals[v], FNAME_Add, true); memcpy(&names.Data[v], &n, sizeof(FName)); }
                    int form = wcsstr(vals[0], L"::") ? 1 : 0; int before = old->Num;   // forma deducida de los nombres (Namespaced si llevan ::)
                    bool ok = ex->SetEnums(names, (UEnum::ECppForm)form);
                    FMemory::Free(names.Data);
                    fwprintf(gLog, L"      -> ampliado a los %d valores de 2019 (antes %d)%ls\n", nv, before, ok ? L"" : L" [SetEnums=false]");
                } else {
                    fwprintf(gLog, L"      -> NO se amplia: el orden de 2018 no es un prefijo del de 2019. Valores 2018 (%d, en ", old->Num); PPath(gLog, ex); fwprintf(gLog, L"):");
                    for (int k = 0; old->Data && k < old->Num && k < 64; ++k) { FString on = old->Data[k].ToString(); fwprintf(gLog, L" [%d]%ls", k, on.Data ? on.Data : L"?"); if (on.Data) FMemory::Free(on.Data); }
                    fwprintf(gLog, L"\n");
                }
            }
            continue;
        }
        UObject* e = StaticConstructObject(gEnumClass, dnlPackage, FName(_wcsdup(name), FNAME_Add, true), (EObjectFlags)0x47, nullptr, false, nullptr);
        if (!e) { fwprintf(gLog, L"    ! enum %ls: no se pudo construir\n", name); continue; }
        TArray<FName, FDefaultAllocator> names = { reinterpret_cast<FName*>(FMemory::Malloc(sizeof(FName) * (nv ? nv : 1), 8)), nv, nv };
        for (int v = 0; v < nv; ++v) { FName n(vals[v], FNAME_Add, true); memcpy(&names.Data[v], &n, sizeof(FName)); }
        bool ok = reinterpret_cast<UEnum*>(e)->SetEnums(names, (UEnum::ECppForm)_wtoi(r.f[2]));
        FMemory::Free(names.Data);
        reinterpret_cast<UField*>(e)->SetMetaData(L"BlueprintType", L"true");
        fwprintf(gLog, L"    + enum /Script/DNL.%ls: %d valores (forma %ls)%ls\n", name, nv, r.f[2], ok ? L"" : L" [SetEnums=false]");
        ++created;
    }
    fwprintf(gLog, L"    Enums nuevos creados: %d; ya existian: %d\n", created, existed);
    fflush(gLog);
}

// Structs nuevos de 2019 (filas STRUCT/SPROP, ya ordenadas: un struct después de los que usa). No hay tipo C++ detrás:
// se crean como structs de script (como los definidos por usuario) y StaticLink(true) calcula su disposición.
static void ApplyStructs(UObject* dnlPackage) {
    int created = 0, existed = 0, members = 0, skipped = 0;
    for (int i = 0; i < gNumRows; ++i) {
        DiffRow& r = gRows[i]; if (r.kind != 2) continue;
        const wchar_t* name = r.f[1];
        if (FindStruct(name)) { ++existed; continue; }
        if (!IsDash(r.f[2])) { fwprintf(gLog, L"    ! struct %ls: tiene super %ls (no soportado); omitido\n", name, r.f[2]); continue; }
        UObject* st = StaticConstructObject(gScriptStructClass, dnlPackage, FName(_wcsdup(name), FNAME_Add, true), (EObjectFlags)0x47, nullptr, false, nullptr);
        if (!st) { fwprintf(gLog, L"    ! struct %ls: no se pudo construir\n", name); continue; }
        // Las filas SPROP siguen el orden de registro del DNL.exe (UHT registra al revés de la declaración) y AddCppProperty
        // antepone: recorriéndolas en orden, los miembros quedan en el orden declarado, el mismo con que el juego los serializa.
        int nmem = 0;
        for (int j = 0; j < gNumRows; ++j) {
            DiffRow& m = gRows[j];
            if (m.kind != 3 || wcscmp(m.f[1], name)) continue;
            Lay L, IL; const wchar_t* why = nullptr;
            bool ok = Resolve(m.f[3], m.f[4], m.f[2], L, why);
            if (ok && L.k == K_Array) { ok = Resolve(m.f[5], m.f[6], m.f[2], IL, why); if (ok && (IL.k == K_Array || IL.k == K_Bool)) { ok = false; why = L"tipo interno de array no soportado"; } }
            if (!ok) { ++skipped; fwprintf(gLog, L"    - miembro omitido %ls.%ls (%ls %ls): %ls\n", name, m.f[2], m.f[3], m.f[4], why); continue; }
            void* p = CreateProp(st, m.f[2], L, 0, L.flags);
            if (!p) { ++skipped; continue; }
            if (L.k == K_Array) CreateProp(reinterpret_cast<UObject*>(p), m.f[2], IL, 0, IL.flags & ~(CPF_EditBP));
            ++nmem;
        }
        UField* f = reinterpret_cast<UField*>(st);
        f->SetMetaData(L"BlueprintType", L"true");
        f->SetMetaData(L"ToolTip", L"[DNL Reflection Patch] Struct de la version final (2019).");
        reinterpret_cast<UStruct*>(st)->StaticLink(true);
        int al = reinterpret_cast<UStruct*>(st)->GetMinAlignment(); if (al < 1) al = 1;
        int sz = reinterpret_cast<UStruct*>(st)->GetPropertiesSize();
        if (sz % al) { sz = (sz + al - 1) / al * al; reinterpret_cast<UStruct*>(st)->SetPropertiesSize(sz); }   // como el tamaño nativo (alineado)
        fwprintf(gLog, L"    + struct /Script/DNL.%ls: %d miembros, tamano 0x%X (juego final %ls)\n", name, nmem, sz, r.f[3]);
        ++created; members += nmem;
    }
    fwprintf(gLog, L"    Structs nuevos creados: %d (%d miembros, %d omitidos); ya existian: %d\n", created, members, skipped, existed);
    fflush(gLog);
}

static void ApplyDiff(UClass* magicCircle) {
    fwprintf(gLog, L"\n[A4] Aplicando la diferencia 2018 -> 2019\n");
    // --- 0) Comprobar en vivo los desplazamientos de UClass/UObject que se usan (si algo no cuadra, no se toca nada).
    {
        const char* mc = reinterpret_cast<const char*>(magicCircle);
        bool okCtor = *reinterpret_cast<void* const*>(mc + kUClass_Ctor) == reinterpret_cast<void*>(&MagicCircleConstructor);
        bool okAro = *reinterpret_cast<void* const*>(mc + kUClass_ARO) == reinterpret_cast<void*>(&AActor::AddReferencedObjects);
        UClass* dino = APrimalDinoCharacter::StaticClass(); UObject* dcdo = dino->GetDefaultObject(false);
        bool okCdo = dcdo && CDOField(dino) == dcdo;
        bool okCls = dcdo && *reinterpret_cast<UClass* const*>(reinterpret_cast<const char*>(dcdo) + kObject_Class) == dino;
        fwprintf(gLog, L"    Comprobacion de desplazamientos: ClassConstructor=%d AddReferencedObjects=%d ClassDefaultObject=%d Class=%d\n", okCtor, okAro, okCdo, okCls);
        if (!(okCtor && okAro && okCdo && okCls)) { fwprintf(gLog, L"    ABORTADO: la disposicion de memoria no es la esperada.\n"); return; }
    }
    gScriptStructClass = FindClass(L"ScriptStruct"); gEnumClass = FindClass(L"Enum");
    if (!ReadDiff()) return;
    ApplyEnums(reinterpret_cast<const UObjectBase*>(magicCircle)->GetOuter());
    ApplyStructs(reinterpret_cast<const UObjectBase*>(magicCircle)->GetOuter());

    // --- 1) Clases nuevas (en orden: un padre nuevo antes que sus hijas).
    int created = 0, existed = 0, failed = 0;
    bool* done = (bool*)calloc(gNumRows, 1);
    for (bool progress = true; progress;) {
        progress = false;
        for (int i = 0; i < gNumRows; ++i) {
            DiffRow& r = gRows[i]; if (r.kind != 0 || done[i]) continue;
            const wchar_t* pkg = r.nf >= 5 && !IsDash(r.f[4]) ? r.f[4] : L"/Script/DNL";
            if (FindPkgClass(pkg, r.f[1])) { done[i] = true; ++existed; progress = true; fwprintf(gLog, L"    clase %ls ya existe\n", r.f[1]); continue; }
            UClass* parent = FindAnyClass(r.f[2]);
            if (!parent) continue;
            UClass* c = CreateGenericClass(r.f[1], parent, pkg);
            done[i] = true; progress = true;
            if (c) { ++created; fwprintf(gLog, L"    + clase %ls.%ls : %ls (tamano heredado 0x%X)\n", pkg, r.f[1], r.f[2], S(c)->GetPropertiesSize()); }
            else { ++failed; fwprintf(gLog, L"    ! clase %ls: el padre %ls no tiene constructor\n", r.f[1], r.f[2]); }
        }
    }
    for (int i = 0; i < gNumRows; ++i) if (gRows[i].kind == 0 && !done[i]) { ++failed; fwprintf(gLog, L"    ! clase %ls: padre %ls no encontrado\n", gRows[i].f[1], gRows[i].f[2]); }
    free(done);
    fwprintf(gLog, L"    Clases nuevas creadas: %d (ya existian %d, fallidas %d)\n", created, existed, failed);
    fflush(gLog);

    // --- 2) Inventario de clases y conjunto afectado (toda la descendencia de cada clase que recibe propiedades).
    TArray<UObject*, FDefaultAllocator> all = { nullptr, 0, 0 };
    GetObjectsOfClass(UClass::StaticClass(), all, true, RF_NoFlags);
    gCI = (CInfo*)calloc(all.Num, sizeof(CInfo)); gNumCI = all.Num;
    for (int i = 0; i < all.Num; ++i) { UClass* c = reinterpret_cast<UClass*>(all.Data[i]); gCI[i] = { c, Depth(c), S(c)->GetPropertiesSize(), S(c)->GetPropertiesSize(), false, false, false }; }
    for (int i = 0; i < gNumRows; ++i) if (gRows[i].kind == 0) if (CInfo* ci = Info(FindAnyClass(gRows[i].f[1]))) ci->isNew = (CDOField(ci->c) == nullptr);
    UClass* mods[512]; int nm = 0; int missingOwner = 0;
    for (int i = 0; i < gNumRows; ++i) {
        if (gRows[i].kind != 1) continue;
        UClass* c = FindAnyClass(gRows[i].f[1]); CInfo* ci = c ? Info(c) : nullptr;
        if (!ci) { ++missingOwner; continue; }
        if (!ci->hasProps && nm < 512) { ci->hasProps = true; mods[nm++] = c; }
    }
    for (int a = 0; a < nm; ++a) for (int b = a + 1; b < nm; ++b) if (Depth(mods[b]) < Depth(mods[a])) { UClass* t = mods[a]; mods[a] = mods[b]; mods[b] = t; }
    int nAff = 0;
    for (int i = 0; i < gNumCI; ++i) for (int m = 0; m < nm; ++m) if (S(gCI[i].c)->IsChildOf(S(mods[m]))) { gCI[i].affected = true; ++nAff; break; }
    fwprintf(gLog, L"    Clases con propiedades nuevas: %d; clases afectadas (con descendencia): %d; filas con clase desconocida: %d\n", nm, nAff, missingOwner);

    // --- 3) Fijar el flujo de referencias del GC de las clases existentes ANTES de añadir nada (el GC nunca leerá las
    //        propiedades nuevas en objetos antiguos). Las clases nuevas se ensamblan al final, ya completas.
    for (int i = 0; i < gNumCI; ++i) if (gCI[i].affected && !gCI[i].isNew) gCI[i].c->AssembleReferenceTokenStream();
    // Instantáneas de los objetos que ya existen de clases afectadas (objetos por defecto y sus subobjetos).
    int cap = 4096, nObjs = 0; UObject** objs = (UObject**)malloc(cap * sizeof(UObject*));
    for (int i = 0; i < gNumCI; ++i) {
        if (!gCI[i].affected) continue;
        TArray<UObject*, FDefaultAllocator> a = { nullptr, 0, 0 }; GetObjectsOfClass(gCI[i].c, a, false, RF_NoFlags);
        for (int j = 0; j < a.Num; ++j) { if (nObjs == cap) { cap *= 2; objs = (UObject**)realloc(objs, cap * sizeof(UObject*)); } objs[nObjs++] = a.Data[j]; }
        if (a.Data) FMemory::Free(a.Data);
    }
    fwprintf(gLog, L"    Objetos existentes de clases afectadas: %d\n", nObjs);
    fflush(gLog);

    // --- 4) Propiedades: de padre a hijo; cada bloque va detrás del mayor tamaño de la descendencia de su clase.
    int nOk = 0, nSkip = 0, nHeur = 0, nDup = 0;
    for (int m = 0; m < nm; ++m) {
        UClass* C = mods[m];
        int maxSub = 0;
        for (int i = 0; i < gNumCI; ++i) if (S(gCI[i].c)->IsChildOf(S(C)) && gCI[i].newSize > maxSub) maxSub = gCI[i].newSize;
        int off = (maxSub + 15) & ~15, start = off;
        for (int i = 0; i < gNumRows; ++i) {
            DiffRow& r = gRows[i];
            if (r.kind != 1 || FindAnyClass(r.f[1]) != C) continue;
            const wchar_t* name = r.f[2]; const wchar_t* why = nullptr;
            if (S(C)->FindPropertyByName(FName(name, FNAME_Find, true))) { ++nDup; continue; }
            {   // En 2019 algunas propiedades se subieron de una subclase al padre: si una descendiente ya la declara, no se duplica.
                bool inSub = false;
                for (int q = 0; q < gNumCI && !inSub; ++q) if (gCI[q].c != C && S(gCI[q].c)->IsChildOf(S(C)) && S(gCI[q].c)->FindPropertyByName(FName(name, FNAME_Find, true))) inSub = true;
                if (inSub) { ++nDup; fwprintf(gLog, L"    = %ls.%ls ya la declara una subclase (en 2019 se movio al padre); no se duplica\n", r.f[1], name); continue; }
            }
            Lay L, IL;
            bool ok = Resolve(r.f[3], r.f[5], name, L, why);
            if (ok && L.k == K_Array) {
                ok = Resolve(r.f[6], r.f[7], name, IL, why);
                if (ok && (IL.k == K_Array || IL.k == K_Bool)) { ok = false; why = L"tipo interno de array no soportado"; }
            }
            if (!ok) { ++nSkip; fwprintf(gLog, L"    - omitida %ls.%ls (%ls %ls / %ls %ls): %ls\n", r.f[1], name, r.f[3], r.f[5], r.f[6], r.f[7], why); continue; }
            off = (off + L.align - 1) & ~(L.align - 1);
            void* p = CreateProp(reinterpret_cast<UObject*>(C), name, L, off, L.flags);
            if (!p) { ++nSkip; continue; }
            Meta(p);
            if (L.k == K_Array) CreateProp(reinterpret_cast<UObject*>(p), name, IL, 0, IL.flags & ~(CPF_EditBP));
            if (L.heur || (L.k == K_Array && IL.heur)) { ++nHeur; fwprintf(gLog, L"    ~ %ls.%ls: referencia de tipo deducida/generica (ref '%ls' / '%ls')\n", r.f[1], name, r.f[5], r.f[7]); }
            if (L.k == K_Struct && gNumStructInits < 512) gStructInits[gNumStructInits++] = { C, p, off };
            if (gNumNewProps < 1024) gNewProps[gNumNewProps++] = { C, p, off, name };
            off += L.size; ++nOk;
        }
        int end = (off + 15) & ~15;
        for (int i = 0; i < gNumCI; ++i) if (S(gCI[i].c)->IsChildOf(S(C)) && gCI[i].newSize < end) { gCI[i].newSize = end; S(gCI[i].c)->SetPropertiesSize(end); }
        fwprintf(gLog, L"    "); PName(gLog, C); fwprintf(gLog, L": bloque 0x%X-0x%X\n", start, end);
    }
    fwprintf(gLog, L"    Propiedades creadas: %d (con tipo deducido/generico: %d), omitidas: %d, ya existentes: %d\n", nOk, nHeur, nSkip, nDup);
    fflush(gLog);

    // --- 5) Reenlazar (StaticLink(false) respeta los offsets nativos) de padre a hijo y fijar tamaños.
    for (int d = 0; d < 64; ++d) for (int i = 0; i < gNumCI; ++i) {
        if (!gCI[i].affected || gCI[i].depth != d) continue;
        S(gCI[i].c)->StaticLink(false);
        if (S(gCI[i].c)->GetPropertiesSize() != gCI[i].newSize) S(gCI[i].c)->SetPropertiesSize(gCI[i].newSize);
    }

    // --- 6) Objetos existentes que no son objetos por defecto: con hueco -> limpiar la zona nueva; sin hueco -> pasan a su
    //        primer ancestro no afectado (quedan inertes; normalmente son subobjetos de objetos por defecto que se recrean).
    int zeroed = 0, downgraded = 0;
    for (int j = 0; j < nObjs; ++j) {
        UObject* o = objs[j];
        UClass* c = reinterpret_cast<const UObjectBase*>(o)->GetClass(); CInfo* ci = Info(c);
        if (!ci || CDOField(c) == o || ci->newSize == ci->oldSize) continue;
        if (FMemory::GetAllocSize(o) >= (size_t)ci->newSize) { FMemory::Memzero(reinterpret_cast<char*>(o) + ci->oldSize, ci->newSize - ci->oldSize); ++zeroed; continue; }
        UClass* safe = c; while (safe && Info(safe) && Info(safe)->affected) safe = SuperOf(safe);
        SetObjClass(o, safe); ++downgraded;
        if (downgraded <= 40) { fwprintf(gLog, L"    objeto antiguo sin hueco -> clase "); PName(gLog, safe); fwprintf(gLog, L": "); Name(o); fwprintf(gLog, L"\n"); }
    }
    free(objs);
    fwprintf(gLog, L"    Objetos antiguos: zona nueva limpiada en %d, neutralizados %d\n", zeroed, downgraded);
    fflush(gLog);

    // --- 7) Objetos por defecto: recrear (de padre a hijo) los de clases afectadas; crear los de las clases nuevas.
    int recreated = 0, fresh = 0, inits = 0;
    for (int d = 0; d < 64; ++d) for (int i = 0; i < gNumCI; ++i) {
        CInfo& ci = gCI[i];
        if (!ci.affected || ci.depth != d) continue;
        UObject* old = CDOField(ci.c);
        if (old) {
            wchar_t newName[256]; FString nmS = reinterpret_cast<const UObjectBaseUtility*>(old)->GetName();
            swprintf(newName, 256, L"%ls_DNLPatchOld", nmS.Data ? nmS.Data : L"Default__Unknown"); if (nmS.Data) FMemory::Free(nmS.Data);
            old->UObject::Rename(newName, nullptr, 0x35u);
            CDOField(ci.c) = nullptr;
        }
        UObject* cdo = ci.c->GetDefaultObject(true);
        if (old) {
            UClass* safe = ci.c; while (safe && Info(safe) && Info(safe)->affected) safe = SuperOf(safe);
            SetObjClass(old, safe); ++recreated;
        } else ++fresh;
        // Valores por defecto de los structs nuevos de esta clase (constructor C++ del struct: colores, pinceles...).
        for (int s = 0; s < gNumStructInits; ++s) if (gStructInits[s].owner == ci.c && cdo) { reinterpret_cast<const UProperty*>(gStructInits[s].prop)->InitializeValue(reinterpret_cast<char*>(cdo) + gStructInits[s].off); ++inits; }
    }
    // Las clases nuevas ensamblan ahora su flujo de referencias (ya con sus propiedades).
    for (int i = 0; i < gNumCI; ++i) if (gCI[i].isNew) gCI[i].c->AssembleReferenceTokenStream();
    fwprintf(gLog, L"    Objetos por defecto recreados: %d, creados: %d, structs inicializados: %d\n", recreated, fresh, inits);

    // --- Funciones nuevas (no afectan a la memoria de los objetos; van al final).
    ApplyFunctions();

    // --- 8) Autocomprobación: cada propiedad nueva se encuentra por nombre en su clase y en toda su descendencia, con su offset.
    int seen = 0, total = 0;
    for (int k = 0; k < gNumNewProps; ++k) for (int i = 0; i < gNumCI; ++i) {
        if (!S(gCI[i].c)->IsChildOf(S(gNewProps[k].owner))) continue;
        ++total;
        UProperty* p = S(gCI[i].c)->FindPropertyByName(FName(gNewProps[k].name, FNAME_Find, true));
        if (p == gNewProps[k].prop && p->GetOffset_ForDebug() == gNewProps[k].off) ++seen;
        else if (total - seen <= 20) { fwprintf(gLog, L"    ? %ls en ", gNewProps[k].name); PName(gLog, gCI[i].c); fwprintf(gLog, L": encontrada en "); PPath(gLog, p); fwprintf(gLog, L" offset %d (esperado %d)\n", p ? p->GetOffset_ForDebug() : -1, gNewProps[k].off); }
    }
    fwprintf(gLog, L"    Autocomprobacion: %d/%d (propiedad x clase descendiente) correctas\n", seen, total);
    if (all.Data) FMemory::Free(all.Data);
}
