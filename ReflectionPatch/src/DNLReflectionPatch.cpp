// DNLReflectionPatch â€” fase A2.
// Sin cabeceras de Epic ni de Snail: declaraciones que coinciden con sÃ­mbolos exportados por los DLL del editor del DevKit.
// 1) Crea la clase nativa /Script/DNL.PrimalStructureMagicCircle (padre Actor, como en el juego final) con sus propiedades.
// 2) AÃ±ade propiedades nuevas a /Script/DNL.PrimalDinoCharacter SOLO si la memoria de los objetos por defecto lo permite.
// Escribe un informe en Game\Saved\ReflectionPatch\.
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <new>
#include <cstdlib>

// ---------------- Declaraciones mÃ­nimas (deben coincidir con los nombres decorados exportados) ----------------
class UObject; class UPackage; class FDefaultAllocator; class FReferenceCollector; class UScriptStruct; class UEnum;
class FString { public: wchar_t* Data; int32_t Num; int32_t Max; };
template<typename T, typename A> class TArray { public: T* Data; int32_t Num; int32_t Max; };
enum EObjectFlags { RF_NoFlags = 0 };
enum EFindName { FNAME_Find = 0, FNAME_Add = 1 };
enum EStaticConstructor { EC_StaticConstructor = 0 };
enum ECppProperty { EC_CppProperty = 0 };

// En este editor FName mide 12 bytes (ComparisonIndex, DisplayIndex, Number): verificado en el cÃ³digo del motor
// (se copia con movsd+mov dword y se pasa por referencia). Debe medir lo mismo aquÃ­ para que el paso de parÃ¡metros coincida.
class FName { public: int32_t ComparisonIndex; int32_t DisplayIndex; int32_t Number; FName(const wchar_t* Name, EFindName FindType, bool bUnused); FString ToString() const; };
static_assert(sizeof(FName) == 12, "FName debe medir 12 bytes");
struct FMemory { static void Free(void* Ptr); static void* Malloc(size_t Count, uint32_t Alignment); static size_t GetAllocSize(void* Original); static void* Memzero(void* Dest, size_t Count); };

class FPostConstructInitializeProperties {
public:
    FPostConstructInitializeProperties();
    ~FPostConstructInitializeProperties();
    UObject* Obj;            // primer miembro en UE 4.5
    char Reserved[504];      // margen: el tamaÃ±o real es menor
};
typedef void (*ClassConstructorType)(const FPostConstructInitializeProperties&);
typedef void (*ClassAddReferencedObjectsType)(UObject*, FReferenceCollector&);

class UObjectBase { public: class UClass* GetClass() const; UObject* GetOuter() const; private: void SetClass(UClass* NewClass); friend void SetObjClass(UObject*, UClass*); };
class UObjectBaseUtility { public: FString GetFullName(const UObject* StopOuter) const; FString GetPathName(const UObject* StopOuter) const; FString GetName() const; };
class UField { public: void SetMetaData(const wchar_t* Key, const wchar_t* InValue); };
class UProperty { public: int GetOffset_ForDebug() const; static UClass* StaticClass(); void InitializeValue(void* Dest) const; };
class UStruct {
public:
    UProperty* FindPropertyByName(FName InName) const; int GetMinAlignment() const;
    int GetPropertiesSize() const; void SetPropertiesSize(int NewSize);
    UStruct* GetSuperStruct() const; bool IsChildOf(const UStruct* SomeBase) const; void StaticLink(bool bRelinkExistingProperties);
    void LinkChild(UField* Child);
};
class UClass {
public:
    UClass(EStaticConstructor, FName InName, uint32_t InSize, uint32_t InClassFlags, uint64_t InClassCastFlags, const wchar_t* InClassConfigName,
           EObjectFlags InFlags, ClassConstructorType InClassConstructor, ClassAddReferencedObjectsType InClassAddReferencedObjects);
    static UClass* StaticClass();
    virtual void Bind();
    UObject* GetDefaultObject(bool bCreateIfNeeded);
    void AssembleReferenceTokenStream();
    void AddFunctionToFunctionMap(class UFunction* NewFunction);
};
class UObjectStatics { public: static UClass* StaticClass(); };   // placeholder (no se usa)
UObject* StaticFindObject(UClass* Class, UObject* InOuter, const wchar_t* Name, bool ExactClass);
class UFunction { public: static void* operator new(size_t Size, UObject* Outer, FName Name, EObjectFlags Flags); static void operator delete(void*, UObject*, FName, EObjectFlags) {}
                  UFunction(const FPostConstructInitializeProperties&, UFunction* InSuperFunction, uint32_t InFunctionFlags, uint16_t InRepOffset, size_t ParamsSize);
                  static UClass* StaticClass(); virtual void Bind(); };
class UEnum { public: enum ECppForm { Regular = 0, Namespaced = 1, EnumClass = 2 };
              bool SetEnums(TArray<FName, FDefaultAllocator>& InNames, ECppForm InCppForm); int FindEnumIndex(FName InName) const; };
struct FObjectInstancingGraph;
UObject* StaticConstructObject(UClass* Class, UObject* InOuter, FName Name, EObjectFlags SetFlags, UObject* Template, bool bCopyTransientsFromClassDefaults, FObjectInstancingGraph* InstanceGraph);
void GetObjectsOfClass(UClass* ClassToLookFor, TArray<UObject*, FDefaultAllocator>& Results, bool bIncludeDerivedClasses, EObjectFlags ExclusionFlags);
void InitializePrivateStaticClass(UClass* TClass_Super_StaticClass, UClass* TClass_PrivateStaticClass, UClass* TClass_WithinClass_StaticClass, const wchar_t* PackageName, const wchar_t* Name);
void UObjectForceRegistration(UObjectBase* Object);

class UObjectClassAccess { public: static UClass* StaticClass(); };
class UObject { public: static UClass* StaticClass(); virtual bool Rename(const wchar_t* NewName, UObject* NewOuter, uint32_t Flags); };
class AActor { public: AActor(const FPostConstructInitializeProperties& PCIP); static UClass* StaticClass();
               static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector); };
class APrimalDinoCharacter { public: static UClass* StaticClass(); };

#define DECL_PROP_NEW static void* operator new(size_t Size, UObject* Outer, FName Name, EObjectFlags Flags); static void operator delete(void*, UObject*, FName, EObjectFlags) {}
class UFloatProperty  { public: DECL_PROP_NEW UFloatProperty(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags); };
class UIntProperty    { public: DECL_PROP_NEW UIntProperty(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags); };
class UBoolProperty   { public: DECL_PROP_NEW UBoolProperty(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags, uint32_t InBitMask, uint32_t InElementSize, bool bIsNativeBool); };
class UObjectProperty { public: DECL_PROP_NEW UObjectProperty(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags, UClass* InClass); };
class UClassProperty  { public: DECL_PROP_NEW UClassProperty(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags, UClass* InMetaClass); };
#define DECL_SIMPLE_PROP(N) class N { public: DECL_PROP_NEW N(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags); };
DECL_SIMPLE_PROP(UDoubleProperty) DECL_SIMPLE_PROP(UInt8Property) DECL_SIMPLE_PROP(UInt16Property) DECL_SIMPLE_PROP(UInt64Property)
DECL_SIMPLE_PROP(UUInt16Property) DECL_SIMPLE_PROP(UUInt32Property) DECL_SIMPLE_PROP(UUInt64Property)
DECL_SIMPLE_PROP(UNameProperty) DECL_SIMPLE_PROP(UStrProperty) DECL_SIMPLE_PROP(UArrayProperty)
class UByteProperty       { public: DECL_PROP_NEW UByteProperty(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags, UEnum* InEnum); };
class UStructProperty     { public: DECL_PROP_NEW UStructProperty(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags, UScriptStruct* InStruct); };
class UWeakObjectProperty { public: DECL_PROP_NEW UWeakObjectProperty(const FPostConstructInitializeProperties&, ECppProperty, int32_t InOffset, uint64_t InFlags, UClass* InClass); };


class IModuleInterface {
public:
    virtual ~IModuleInterface() {}
    virtual void StartupModule() {}
    virtual void PreUnloadCallback() {}
    virtual void PostLoadCallback() {}
    virtual void ShutdownModule() {}
    virtual bool SupportsDynamicReloading() { return false; }
    virtual bool SupportsAutomaticShutdown() { return true; }
    virtual bool IsGameModule() const { return false; }
};
class FDNLReflectionPatchModule : public IModuleInterface {};

// ---------------- Constantes de UE 4.5 ----------------
static UObject* const ANY_PACKAGE = reinterpret_cast<UObject*>(-1);
static const EObjectFlags RF_PropFlags  = (EObjectFlags)0x45;   // RF_Public|RF_Transient|RF_Native (igual que el juego final)
static const EObjectFlags RF_ClassFlags = (EObjectFlags)0xC7;   // RF_Public|RF_Standalone|RF_Transient|RF_Native|RF_RootSet
static const uint32_t CLASS_NativeConstructedIntrinsic = 0x30000080u; // CLASS_Intrinsic|CLASS_Constructed|CLASS_Native
static const uint64_t CPF_EditBP = 0x5ull;                      // CPF_Edit|CPF_BlueprintVisible
static const uint64_t CPF_POD = 0x5ull | 0x200ull | 0x40000000ull; // + CPF_ZeroConstructor|CPF_IsPlainOldData

// ---------------- Utilidades ----------------
// Desplazamientos de UClass en este editor (desensamblado del constructor exportado UClass::UClass(EStaticConstructor,...)):
static const int kUClass_Ctor = 0xA8, kUClass_ARO = 0xB0, kUClass_Flags = 0xB8, kUClass_CastFlags = 0xC0, kUClass_ConfigName = 0xE4, kUClass_CDO = 0x110;
static const int kObject_Class = 0x10;
static const uint32_t CLASS_ScriptInheritNoDeprecated = 0x2 | 0x4 | 0x8 | 0x200 | 0x400 | 0x800 | 0x1000 | 0x2000 | 0x10000 | 0x20000 | 0x200000 | 0x800000 | 0x8000000 | 0x40000000u;
static uint32_t InheritedClassFlags(const UClass* parent) { return CLASS_NativeConstructedIntrinsic | (*reinterpret_cast<const uint32_t*>(reinterpret_cast<const char*>(parent) + kUClass_Flags) & CLASS_ScriptInheritNoDeprecated); }
static uint64_t CastFlagsOf(const UClass* c) { return *reinterpret_cast<const uint64_t*>(reinterpret_cast<const char*>(c) + kUClass_CastFlags); }
static FILE* gLog = nullptr;
static void Name(const void* o, bool path = false) {
    if (!o) { fwprintf(gLog, L"(null)"); return; }
    const UObjectBaseUtility* u = reinterpret_cast<const UObjectBaseUtility*>(o);
    FString s = path ? u->GetPathName(nullptr) : u->GetFullName(nullptr);
    fwprintf(gLog, L"%ls", s.Data ? s.Data : L"");
    if (s.Data) FMemory::Free(s.Data);
}
static UClass* FindClass(const wchar_t* n) { return reinterpret_cast<UClass*>(StaticFindObject(UClass::StaticClass(), ANY_PACKAGE, n, false)); }
static UStruct* S(UClass* c) { return reinterpret_cast<UStruct*>(c); }

static const wchar_t* kCategory = L"DNL 2019 (Shard of Faith)";
static void Meta(void* prop) {
    UField* f = reinterpret_cast<UField*>(prop);
    f->SetMetaData(L"Category", kCategory);
    f->SetMetaData(L"ToolTip", L"[DNL Reflection Patch] Propiedad de la version final (2019). Solo tiene efecto en el juego.");
}
static void* gLastProp = nullptr;   // Ãºltimo objeto propiedad creado (para descubrir desplazamientos internos)
static void* Track(void* p) { Meta(p); gLastProp = p; return p; }
static void* AddFloat(UClass* c, const wchar_t* n, int32_t off) { FPostConstructInitializeProperties p; return Track(new (reinterpret_cast<UObject*>(c), FName(n, FNAME_Add, true), RF_PropFlags) UFloatProperty(p, EC_CppProperty, off, CPF_POD)); }
static void* AddBool(UClass* c, const wchar_t* n, int32_t off)  { FPostConstructInitializeProperties p; return Track(new (reinterpret_cast<UObject*>(c), FName(n, FNAME_Add, true), RF_PropFlags) UBoolProperty(p, EC_CppProperty, off, CPF_POD, 1u, 1u, true)); }
static void* AddObject(UClass* c, const wchar_t* n, int32_t off, UClass* type) { FPostConstructInitializeProperties p; return Track(new (reinterpret_cast<UObject*>(c), FName(n, FNAME_Add, true), RF_PropFlags) UObjectProperty(p, EC_CppProperty, off, CPF_EditBP, type)); }
static void* AddClass(UClass* c, const wchar_t* n, int32_t off, UClass* meta) { FPostConstructInitializeProperties p; return Track(new (reinterpret_cast<UObject*>(c), FName(n, FNAME_Add, true), RF_PropFlags) UClassProperty(p, EC_CppProperty, off, CPF_EditBP, meta)); }

// ---------------- Volcado de reflexiÃ³n (A3) ----------------
struct FOffsets { int children = -1, next = -1, flags = -1, propClass = -1, metaClass = -1; };
static FOffsets gOff;
static void* gPropGrab = nullptr; static void* gPropMonster = nullptr;
static int ScanPtr(const void* obj, int from, int to, const void* value) {
    for (int o = from; o <= to; o += 8) if (*reinterpret_cast<const void* const*>(reinterpret_cast<const char*>(obj) + o) == value) return o;
    return -1;
}
static int ScanU64(const void* obj, int from, int to, uint64_t value) {
    for (int o = from; o <= to; o += 8) if (*reinterpret_cast<const uint64_t*>(reinterpret_cast<const char*>(obj) + o) == value) return o;
    return -1;
}
static void Str(FILE* f, FString s) { fwprintf(f, L"%ls", s.Data ? s.Data : L""); if (s.Data) FMemory::Free(s.Data); }
static void PName(FILE* f, const void* o) { if (!o) { fwprintf(f, L"-"); return; } Str(f, reinterpret_cast<const UObjectBaseUtility*>(o)->GetName()); }
static void PPath(FILE* f, const void* o) { if (!o) { fwprintf(f, L"-"); return; } Str(f, reinterpret_cast<const UObjectBaseUtility*>(o)->GetPathName(nullptr)); }
static bool StartsWith(FString s, const wchar_t* pre) { bool r = s.Data && wcsncmp(s.Data, pre, wcslen(pre)) == 0; if (s.Data) FMemory::Free(s.Data); return r; }

// Conjunto simple de punteros (para validar candidatos sin desreferenciar memoria arbitraria).
struct PtrSet { void** v = nullptr; int n = 0, cap = 0;
    void add(void* p) { if (n == cap) { cap = cap ? cap * 2 : 4096; v = (void**)realloc(v, cap * sizeof(void*)); } v[n++] = p; }
    void sort() { qsort(v, n, sizeof(void*), [](const void* a, const void* b) { auto x = *(uintptr_t*)a, y = *(uintptr_t*)b; return x < y ? -1 : x > y ? 1 : 0; }); }
    bool has(const void* p) const { int lo = 0, hi = n - 1; while (lo <= hi) { int m = (lo + hi) / 2; if (v[m] == p) return true; if ((uintptr_t)v[m] < (uintptr_t)p) lo = m + 1; else hi = m - 1; } return false; } };
static void Collect(UClass* cls, PtrSet& s) { TArray<UObject*, FDefaultAllocator> a = { nullptr, 0, 0 }; GetObjectsOfClass(cls, a, true, RF_NoFlags); for (int i = 0; i < a.Num; ++i) s.add(a.Data[i]); if (a.Data) FMemory::Free(a.Data); s.sort(); }

static bool DiscoverOffsets(UClass* mc, UClass* dino) {
    gOff.children = ScanPtr(mc, 0x28, 0x1A8, gPropMonster);                 // Children = Ãºltimo campo aÃ±adido
    gOff.next = ScanPtr(gPropMonster, 0x28, 0x80, gPropGrab);               // Next = campo anterior
    // PropertyFlags: el motor aÃ±ade bits propios, asÃ­ que se busca un uint64 que CONTENGA los flags pasados.
    for (int o = 0x40; o <= 0x80 && gOff.flags < 0; o += 8) {
        uint64_t v = *reinterpret_cast<const uint64_t*>(reinterpret_cast<const char*>(gPropGrab) + o);
        if ((v & CPF_POD) == CPF_POD && (v >> 48) == 0) gOff.flags = o;
    }
    gOff.propClass = ScanPtr(gPropMonster, 0x60, 0x100, dino);              // UObjectPropertyBase::PropertyClass
    if (gOff.flags < 0) { fwprintf(gLog, L"[A3] qwords de bCanGrabEnergy:"); for (int o = 0x38; o <= 0x90; o += 8) fwprintf(gLog, L" %X:%llX", o, *reinterpret_cast<const unsigned long long*>(reinterpret_cast<const char*>(gPropGrab) + o)); fwprintf(gLog, L"\n"); }
    fwprintf(gLog, L"[A3] Desplazamientos: Children=0x%X Next=0x%X PropertyFlags=0x%X PropertyClass=0x%X\n", gOff.children, gOff.next, gOff.flags, gOff.propClass);
    return gOff.children > 0 && gOff.next > 0 && gOff.flags > 0 && gOff.propClass > 0;
}

static void DumpField(FILE* f, const void* fld, const wchar_t* owner, const PtrSet& types, int depth);
static void DumpProps(FILE* f, const void* strct, const wchar_t* tag, const PtrSet& types) {
    const void* fld = *reinterpret_cast<void* const*>(reinterpret_cast<const char*>(strct) + gOff.children);
    int guard = 0;
    while (fld && guard++ < 4000) { DumpField(f, fld, tag, types, 0); fld = *reinterpret_cast<void* const*>(reinterpret_cast<const char*>(fld) + gOff.next); }
}
static void DumpField(FILE* f, const void* fld, const wchar_t* tag, const PtrSet& types, int depth) {
    UClass* fc = reinterpret_cast<const UObjectBase*>(fld)->GetClass();
    FString cn = reinterpret_cast<const UObjectBaseUtility*>(fc)->GetName();
    bool isFunc = cn.Data && wcscmp(cn.Data, L"Function") == 0;
    if (isFunc) {
        fwprintf(f, L"%lsF\t", depth ? L"  " : L""); PName(f, fld); fwprintf(f, L"\n");
        DumpProps(f, fld, L"param", types);
    } else if (cn.Data && wcsstr(cn.Data, L"Property")) {
        const char* p = reinterpret_cast<const char*>(fld);
        int dim = *reinterpret_cast<const int32_t*>(p + 0x40), esz = *reinterpret_cast<const int32_t*>(p + 0x44);
        uint64_t fl = *reinterpret_cast<const uint64_t*>(p + gOff.flags);
        fwprintf(f, L"%ls%ls\t", depth ? L"    " : L"", tag); PName(f, fld); fwprintf(f, L"\t%ls\t0x%X\t%d\t%d\t0x%llX\t", cn.Data,
            reinterpret_cast<const UProperty*>(fld)->GetOffset_ForDebug(), esz, dim, (unsigned long long)fl);
        // Referencias de tipo (clase/struct/enum/propiedad interna): candidatos validados contra el conjunto de tipos conocidos.
        int printed = 0;
        for (int o = 0xA8; o <= 0xB8; o += 8) {
            const void* q = *reinterpret_cast<const void* const*>(p + o);
            if (q && types.has(q)) { if (printed++) fwprintf(f, L","); PPath(f, q); }
        }
        if (!printed) fwprintf(f, L"-");
        fwprintf(f, L"\n");
        if (wcscmp(cn.Data, L"ArrayProperty") == 0) {   // propiedad interna del array: es un hijo cuyo outer es el array
            for (int o = 0xA8; o <= 0xB8; o += 8) {
                const void* q = *reinterpret_cast<const void* const*>(p + o);
                if (q && types.has(q)) {
                    UClass* qc = reinterpret_cast<const UObjectBase*>(q)->GetClass();
                    FString qn = reinterpret_cast<const UObjectBaseUtility*>(qc)->GetName();
                    bool isProp = qn.Data && wcsstr(qn.Data, L"Property"); if (qn.Data) FMemory::Free(qn.Data);
                    if (isProp) DumpField(f, q, L"inner", types, depth + 1);
                }
            }
        }
    }
    if (cn.Data) FMemory::Free(cn.Data);
}

static void DumpReflection(const wchar_t* path) {
    FILE* f = nullptr; _wfopen_s(&f, path, L"w, ccs=UTF-8"); if (!f) return;
    UClass* scriptStruct = FindClass(L"ScriptStruct"); UClass* enumClass = FindClass(L"Enum");
    PtrSet types; // clases, structs, enums y propiedades: destinos vÃ¡lidos de referencias de tipo
    Collect(UClass::StaticClass(), types); if (scriptStruct) Collect(scriptStruct, types); if (enumClass) Collect(enumClass, types);
    { PtrSet props; Collect(UProperty::StaticClass(), props); for (int i = 0; i < props.n; ++i) types.add(props.v[i]); types.sort(); free(props.v); }
    fwprintf(f, L"# Reflexion /Script/DNL del DevKit (2018). Formato: C|S\\tNombre\\tPadre\\tTamano ; P/param/inner\\tNombre\\tTipo\\tOffset\\tElemSize\\tArrayDim\\tFlags\\tRefTipo ; F\\tFuncion ; E\\tNombre\\tValores\n");
    UClass* kinds[2] = { UClass::StaticClass(), scriptStruct };
    const wchar_t* kindTag[2] = { L"C", L"S" };
    for (int k = 0; k < 2; ++k) {
        if (!kinds[k]) continue;
        TArray<UObject*, FDefaultAllocator> a = { nullptr, 0, 0 }; GetObjectsOfClass(kinds[k], a, k == 0, RF_NoFlags);
        for (int i = 0; i < a.Num; ++i) {
            if (!StartsWith(reinterpret_cast<const UObjectBaseUtility*>(a.Data[i])->GetPathName(nullptr), L"/Script/DNL.")) continue;
            const UStruct* s = reinterpret_cast<const UStruct*>(a.Data[i]);
            fwprintf(f, L"%ls\t", kindTag[k]); PName(f, s); fwprintf(f, L"\t"); PPath(f, s->GetSuperStruct()); fwprintf(f, L"\t0x%X\n", s->GetPropertiesSize());
            DumpProps(f, s, L"P", types);
        }
        if (a.Data) FMemory::Free(a.Data);
    }
    if (enumClass) {   // enums: buscar el TArray de nombres (FName de 12 bytes) dentro del objeto
        TArray<UObject*, FDefaultAllocator> a = { nullptr, 0, 0 }; GetObjectsOfClass(enumClass, a, true, RF_NoFlags);
        for (int i = 0; i < a.Num; ++i) {
            if (!StartsWith(reinterpret_cast<const UObjectBaseUtility*>(a.Data[i])->GetPathName(nullptr), L"/Script/DNL.")) continue;
            fwprintf(f, L"E\t"); PName(f, a.Data[i]); fwprintf(f, L"\t");
            const char* p = reinterpret_cast<const char*>(a.Data[i]);
            for (int o = 0x30; o <= 0x70; o += 8) {
                const FName* data = *reinterpret_cast<const FName* const*>(p + o);
                int num = *reinterpret_cast<const int32_t*>(p + o + 8), mx = *reinterpret_cast<const int32_t*>(p + o + 12);
                if (data && num > 0 && num <= 512 && mx >= num && mx <= 4096 && FMemory::GetAllocSize((void*)data) >= (size_t)num * 12) {
                    for (int j = 0; j < num; ++j) { if (j) fwprintf(f, L","); Str(f, data[j].ToString()); }
                    break;
                }
            }
            fwprintf(f, L"\n");
        }
        if (a.Data) FMemory::Free(a.Data);
    }
    fclose(f);
    free(types.v);
}

// Constructor de la clase dinÃ¡mica: el objeto es, en C++, un AActor (igual que un Blueprint hijo de Actor).
static void MagicCircleConstructor(const FPostConstructInitializeProperties& PCIP) {
    UObject* obj = PCIP.Obj;
    if (obj) new (reinterpret_cast<void*>(obj)) AActor(PCIP);
}

// ---------------- Parte 1: clase nueva ----------------
static UClass* CreateMagicCircleClass() {
    if (UClass* existing = FindClass(L"PrimalStructureMagicCircle")) { fwprintf(gLog, L"[1] Ya existe, no se crea de nuevo\n"); return existing; }
    const uint32_t ClassSize = 0x578;                        // tamaÃ±o de APrimalStructureMagicCircle en el DNL.exe final
    void* mem = FMemory::Malloc(0x400, 16); FMemory::Memzero(mem, 0x400);   // UClass mide 0x190 en el juego final; margen amplio
    UClass* cls = new (mem) UClass(EC_StaticConstructor, FName(L"PrimalStructureMagicCircle", FNAME_Add, true), ClassSize,
                                   InheritedClassFlags(AActor::StaticClass()), CastFlagsOf(AActor::StaticClass()), L"Engine", RF_ClassFlags,
                                   &MagicCircleConstructor, &AActor::AddReferencedObjects);
    InitializePrivateStaticClass(AActor::StaticClass(), cls, UObject::StaticClass(), L"/Script/DNL", L"PrimalStructureMagicCircle");
    UObjectForceRegistration(reinterpret_cast<UObjectBase*>(cls));

    // Propiedades (nombres y tipos recuperados de los Blueprints cocinados y del cÃ³digo de replicaciÃ³n del juego final).
    int32_t off = 0x498;   // tamaÃ±o de AActor en este editor
    const wchar_t* floats[] = { L"MaxEnergyValue", L"InitialEnergyValue", L"CurrentEnergyValue", L"EnergyDecreaseBaseValue",
                                L"EnergyDecreaseMultiplierByMonsterLv", L"EnergyPassMultiplier", L"EnergyPerfectMultiplier",
                                L"EnergyOverheatMultiplier", L"EnergyOverloadMultiplier", L"ConsumeEnergyPercentPerGrabbed" };
    for (auto f : floats) { AddFloat(cls, f, off); off += 4; }
    gPropGrab = AddBool(cls, L"bCanGrabEnergy", off); off += 4;
    off = (off + 7) & ~7;
    gPropMonster = AddObject(cls, L"TamingMonster", off, APrimalDinoCharacter::StaticClass()); off += 8;

    UField* f = reinterpret_cast<UField*>(cls);
    f->SetMetaData(L"BlueprintType", L"true");
    f->SetMetaData(L"IsBlueprintBase", L"true");
    f->SetMetaData(L"ToolTip", L"[DNL Reflection Patch] Clase del juego final (Shard of Faith). Comportamiento solo en el juego.");
    cls->UClass::Bind();
    S(cls)->StaticLink(false);
    if (S(cls)->GetPropertiesSize() < (int)ClassSize) S(cls)->SetPropertiesSize(ClassSize);
    fwprintf(gLog, L"[1] Clase creada: "); Name(cls); fwprintf(gLog, L"\n    padre: "); Name(S(cls)->GetSuperStruct(), true);
    fwprintf(gLog, L"\n    PropertiesSize=0x%X, propiedades hasta 0x%X\n", S(cls)->GetPropertiesSize(), off);
    // El objeto por defecto se crea despues, al aplicar la diferencia completa (que anade mas propiedades a esta clase).
    fwprintf(gLog, L"    Busqueda por nombre tras registrar: "); Name(FindClass(L"PrimalStructureMagicCircle")); fwprintf(gLog, L"\n");
    return cls;
}

#include "DNLApplyDiff.inl"

extern "C" __declspec(dllexport) IModuleInterface* InitializeModule() {
    if (GetEnvironmentVariableW(L"DNLPATCH_DISABLE", nullptr, 0) > 0) return new FDNLReflectionPatchModule();   // linea base sin parche
    CreateDirectoryW(L"..\\..\\..\\Game\\Saved\\ReflectionPatch", nullptr);
    _wfopen_s(&gLog, L"..\\..\\..\\Game\\Saved\\ReflectionPatch\\ReflectionPatch_report.txt", L"w, ccs=UTF-8");
    if (gLog) {
        fwprintf(gLog, L"DNLReflectionPatch A2\n");
        UClass* mc = CreateMagicCircleClass();
        fflush(gLog);
        wchar_t dumpPath[512] = { 0 };
        if (mc && GetEnvironmentVariableW(L"DNLPATCH_DUMP", dumpPath, 512) > 0) {
            if (DiscoverOffsets(mc, APrimalDinoCharacter::StaticClass())) { DumpReflection(dumpPath); fwprintf(gLog, L"[A3] Volcado escrito en %ls\n", dumpPath); }
            else fwprintf(gLog, L"[A3] No se pudieron descubrir los desplazamientos; sin volcado\n");
            fflush(gLog);
        }
        if (mc) ApplyDiff(mc);
        fwprintf(gLog, L"\nFIN\n");
        fclose(gLog); gLog = nullptr;
    }
    return new FDNLReflectionPatchModule();
}
