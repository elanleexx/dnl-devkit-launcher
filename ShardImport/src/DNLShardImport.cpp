// DNLShardImport — importador por lotes para el DevKit (UE 4.5), sin cabeceras de Epic.
// Solo actúa si la variable de entorno DNLSHARD_JOBS apunta a un fichero de trabajos (UTF-8, TSV):
//   skel  <fbx>  </Game/ruta/paquete>  <NombreAsset>
//   anim  <fbx>  </Game/ruta/paquete>  <NombreAsset>  </Game/ruta/Esqueleto.Esqueleto>
//   static <fbx> </Game/ruta/paquete>  <NombreAsset>
//   tex   <dds|tga|png> </Game/ruta/paquete> <NombreAsset>
//   sound <wav>  </Game/ruta/paquete>  <NombreAsset>
//   launder -    </Game/ruta/paquete>  <NombreAsset>            (paquete cocinado copiado a Content -> paquete de editor)
//   meshmat -    </Game/ruta/paquete>  <NombreAsset>  <mat0|mat1|...>   (ranuras de material de una malla)
// Importa con UFactory::StaticImportObject y la fábrica adecuada (FbxFactory/TextureFactory/SoundFactory), configura las opciones
// FBX por reflexión (sin diálogos: GIsAutomationTesting) y guarda cada paquete. Informe: Game\Saved\ShardImport\report.txt.
// Se ejecuta desde un temporizador (WM_TIMER) cuando el editor ya ha terminado de arrancar; al acabar cierra el editor.
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cwchar>
#include <cstring>
#include <new>

class UObject; class UPackage; class FOutputDevice; class FFeedbackContext; class ULinkerLoad; class ITargetPlatform;
class FString { public: wchar_t* Data; int32_t Num; int32_t Max; };
enum EObjectFlags { RF_NoFlags = 0 };
enum EFindName { FNAME_Find = 0, FNAME_Add = 1 };
class FName { public: int32_t ComparisonIndex; int32_t DisplayIndex; int32_t Number; FName(const wchar_t* Name, EFindName FindType, bool bUnused); };
static_assert(sizeof(FName) == 12, "FName 12 bytes");
struct FDateTime { int64_t Ticks; };
struct FWindowsPlatformMisc { static void RequestExit(bool Force); };
struct FMemory { static void Free(void* Ptr); static void* Malloc(size_t Count, uint32_t Alignment); };
class UObjectBaseUtility { public: FString GetPathName(const UObject* StopOuter) const; void MarkPackageDirty() const; };
class UObjectBase { public: class UClass* GetClass() const; };
class UObject { public: void PostEditChange(); virtual bool Rename(const wchar_t* NewName, UObject* NewOuter, uint32_t Flags); };
class UProperty { public: int GetOffset_ForDebug() const; };
class UStruct { public: UProperty* FindPropertyByName(FName InName) const; };
class UClass { public: static UClass* StaticClass(); UObject* GetDefaultObject(bool bCreateIfNeeded); };
class UEnum { public: int32_t FindEnumIndex(FName InName) const; };
class USoundNode;
class USoundCue { public: void CreateGraph(); void SetupSoundNode(USoundNode* InSoundNode, bool bSelectNewNode); void LinkGraphNodesFromSoundNodes(); };

class UPackage { public: static bool SavePackage(UPackage* InOuter, UObject* Base, EObjectFlags TopLevelFlags, const wchar_t* Filename, FOutputDevice* Error,
                                                  ULinkerLoad* Conform, bool bForceByteSwapping, bool bWarnOfLongFilename, uint32_t SaveFlags,
                                                  const ITargetPlatform* TargetPlatform, const FDateTime& FinalTimeStamp); };
UPackage* CreatePackage(UObject* InOuter, const wchar_t* PackageName);
UPackage* GetTransientPackage();
UPackage* LoadPackage(UPackage* InOuter, const wchar_t* InLongPackageName, uint32_t LoadFlags);
UObject* StaticFindObject(UClass* Class, UObject* InOuter, const wchar_t* Name, bool ExactClass);
struct FObjectInstancingGraph;
UObject* StaticConstructObject(UClass* Class, UObject* InOuter, FName Name, EObjectFlags SetFlags, UObject* Template, bool bCopyTransientsFromClassDefaults, FObjectInstancingGraph* InstanceGraph);
__declspec(dllimport) extern FFeedbackContext* GWarn;

class IModuleInterface { public: virtual ~IModuleInterface() {} virtual void StartupModule() {} virtual void PreUnloadCallback() {} virtual void PostLoadCallback() {}
    virtual void ShutdownModule() {} virtual bool SupportsDynamicReloading() { return false; } virtual bool SupportsAutomaticShutdown() { return true; } virtual bool IsGameModule() const { return false; } };
class FImportModule : public IModuleInterface {};

typedef UObject* (*StaticImportObjectFn)(UClass* Class, UObject* InOuter, FName Name, EObjectFlags Flags, const wchar_t* Filename, UObject* Context,
                                         UObject* InFactory, const wchar_t* Parms, FFeedbackContext* Warn, int32_t MaxImportSize);
static UObject* const ANY_PACKAGE = reinterpret_cast<UObject*>(-1);
static FILE* gLog = nullptr;
static FARPROC Proc(const wchar_t* dll, const char* sym) { return GetProcAddress(GetModuleHandleW(dll), sym); }
static void Name(const void* o) { if (!o) { fwprintf(gLog, L"(null)"); return; } FString s = reinterpret_cast<const UObjectBaseUtility*>(o)->GetPathName(nullptr); fwprintf(gLog, L"%ls", s.Data ? s.Data : L""); if (s.Data) FMemory::Free(s.Data); }
static UClass* FindClass(const wchar_t* n) { return reinterpret_cast<UClass*>(StaticFindObject(UClass::StaticClass(), ANY_PACKAGE, n, false)); }
static UClass* ClassOf(const void* o) { return o ? reinterpret_cast<const UObjectBase*>(o)->GetClass() : nullptr; }
static UProperty* Prop(UObject* o, const wchar_t* n) { return o ? reinterpret_cast<UStruct*>(ClassOf(o))->FindPropertyByName(FName(n, FNAME_Find, true)) : nullptr; }
static bool SetBool(UObject* o, const wchar_t* n, bool v) {
    UProperty* p = Prop(o, n); if (!p) return false;
    const uint8_t* bp = reinterpret_cast<const uint8_t*>(p) + 0xA8;      // UBoolProperty: FieldSize, ByteOffset, ByteMask, FieldMask
    uint8_t* byte = reinterpret_cast<uint8_t*>(o) + p->GetOffset_ForDebug() + bp[1];
    if (v) *byte |= bp[2]; else *byte &= ~bp[2];
    return true;
}
static bool SetByte(UObject* o, const wchar_t* n, uint8_t v) { UProperty* p = Prop(o, n); if (!p) return false; reinterpret_cast<uint8_t*>(o)[p->GetOffset_ForDebug()] = v; return true; }
static bool SetObj(UObject* o, const wchar_t* n, UObject* v) { UProperty* p = Prop(o, n); if (!p) return false; *reinterpret_cast<UObject**>(reinterpret_cast<char*>(o) + p->GetOffset_ForDebug()) = v; return true; }
static UObject* GetObj(UObject* o, const wchar_t* n) { UProperty* p = Prop(o, n); return p ? *reinterpret_cast<UObject**>(reinterpret_cast<char*>(o) + p->GetOffset_ForDebug()) : nullptr; }
static bool GetBool(UObject* o, const wchar_t* n) {
    UProperty* p = Prop(o, n); if (!p) return false;
    const uint8_t* bp = reinterpret_cast<const uint8_t*>(p) + 0xA8;
    return (reinterpret_cast<uint8_t*>(o)[p->GetOffset_ForDebug() + bp[1]] & bp[2]) != 0;
}

static UObject* LoadByPath(const wchar_t* objPath) {   // "/Game/A/B.B"
    wchar_t pkg[512]; wcsncpy_s(pkg, objPath, _TRUNCATE); wchar_t* dot = wcschr(pkg, L'.'); if (dot) *dot = 0;
    UPackage* p = LoadPackage(nullptr, pkg, 0); if (!p) return nullptr;
    const wchar_t* nm = dot ? wcschr(objPath, L'.') + 1 : objPath;
    return StaticFindObject(FindClass(L"Object"), reinterpret_cast<UObject*>(p), nm, false);
}
static void PackageFile(wchar_t* out, size_t n, const wchar_t* pkgPath, bool map) {   // /Game/X/Y -> ../../../Game/Content/X/Y.uasset
    swprintf(out, n, L"..\\..\\..\\Game\\Content\\%ls%ls", pkgPath + 6, map ? L".umap" : L".uasset");
    for (wchar_t* c = out; *c; ++c) if (*c == L'/') *c = L'\\';
}
static void EnsureDirs(const wchar_t* file) {
    wchar_t d[1024]; wcsncpy_s(d, file, _TRUNCATE);
    for (wchar_t* c = d; *c; ++c) if (*c == L'\\' && c != d) { *c = 0; CreateDirectoryW(d, nullptr); *c = L'\\'; }
}

static int gOk = 0, gFail = 0, gSkip = 0; static bool gUsedExistingSkeleton = false;

// "launder <pkg> <asset>": el paquete cocinado del juego (copiado antes a Content en su ruta) se carga en el editor —que lo
// acepta con PKG_FilterEditorOnly— y se vuelve a guardar como paquete normal de editor. Sirve para materiales, instancias y
// funciones de material, cuyos grafos completos siguen en los paquetes del juego.
// --- SoundCue -----------------------------------------------------------------------------------------------------------
// USoundCue::PostLoad de este editor recorre SoundCueGraph->Nodes sin comprobar si es nulo; los SoundCue cocinados no traen grafo.
// 1) PatchSoundCuePostLoad: solo en este proceso, el «je» que salta el bloque «if (GIsEditor)» pasa a «jmp» (se comprueban los
//    bytes exactos antes). 2) FixSoundCue: reconstruye AllNodes (solo de editor, tampoco viene cocinado) recorriendo FirstNode y
//    ChildNodes, crea el grafo y un nodo de grafo por cada nodo de sonido, los enlaza y los coloca por profundidad.
static bool gCuePatched = false;
static void PatchSoundCuePostLoad() {
    if (gCuePatched) return;
    uint8_t* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(L"UE4Editor-Engine.dll")); if (!base) return;
    uint8_t* je = base + 0x90BC83;
    static const uint8_t expectNext[] = { 0x48, 0x8B, 0x86, 0xD8, 0x00, 0x00, 0x00, 0x8B, 0x58, 0x48 };   // mov rax,[rsi+D8]; mov ebx,[rax+48]
    if (je[0] != 0x0F || je[1] != 0x84 || memcmp(je + 6, expectNext, sizeof(expectNext)) != 0) { if (gLog) fwprintf(gLog, L"   aviso: USoundCue::PostLoad no coincide; sin parche\n"); return; }
    int32_t rel = *reinterpret_cast<int32_t*>(je + 2);
    DWORD old; VirtualProtect(je, 6, PAGE_EXECUTE_READWRITE, &old);
    je[0] = 0xE9; *reinterpret_cast<int32_t*>(je + 1) = rel + 1; je[5] = 0x90;
    VirtualProtect(je, 6, old, &old); FlushInstructionCache(GetCurrentProcess(), je, 6);
    gCuePatched = true;
}
// --- Blueprints ---------------------------------------------------------------------------------------------------------
// El editor regenera (recompila) cada Blueprint al cargarlo; uno blanqueado no tiene grafos, así que la regeneración vacía sus
// funciones (bytecode perdido). FBlueprintEditorUtils::ShouldRegenerateBlueprint (UnrealEd) devuelve
//   !GGlobal && (BP+0x60 & 1 [bRecompileOnLoad]) && !(BP+0x78 & 2).
// En el proceso del importador se fuerza a devolver false (xor al,al; ret) y en cada Blueprint blanqueado se guarda
// bRecompileOnLoad = false para que el editor del usuario tampoco lo regenere.
static bool gNoRegen = false;
static void PatchNoBlueprintRegeneration() {
    if (gNoRegen) return;
    uint8_t* f = reinterpret_cast<uint8_t*>(GetProcAddress(GetModuleHandleW(L"UE4Editor-UnrealEd.dll"), "?ShouldRegenerateBlueprint@FBlueprintEditorUtils@@SA_NPEAVUBlueprint@@@Z"));
    if (!f) return;
    static const uint8_t expect[] = { 0x48, 0x8B, 0x05 };                       // mov rax,[rip+x]
    if (memcmp(f, expect, 3) != 0 || f[7] != 0x80 || f[8] != 0x38) { if (gLog) fwprintf(gLog, L"   aviso: ShouldRegenerateBlueprint no coincide; sin parche\n"); return; }
    DWORD old; VirtualProtect(f, 3, PAGE_EXECUTE_READWRITE, &old);
    f[0] = 0x32; f[1] = 0xC0; f[2] = 0xC3;                                      // xor al,al; ret
    VirtualProtect(f, 3, old, &old); FlushInstructionCache(GetCurrentProcess(), f, 3);
    gNoRegen = true;
}
// En el proceso del importador tampoco se recompila el bytecode de ningún Blueprint al cargarlo
// (UBlueprintGeneratedClass::ConditionalRecompileClass, virtual): si se recompila un padre del DevKit con grafos, su función
// vieja se renombra y pasa al paquete transitorio, y el hijo blanqueado guardaría una referencia rota a ella (Function_NNN).
static const void* RealFn(const void* p);
static void NoRecompileHook(UObject* self, void* objLoaded) {}
static int gNoRecompileSlots = 0;
static void PatchNoRecompileAll() {
    if (gNoRecompileSlots) return;
    const void* target = RealFn(reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleW(L"UE4Editor-Engine.dll"),
        "?ConditionalRecompileClass@UBlueprintGeneratedClass@@UEAAXPEAV?$TArray@PEAVUObject@@VFDefaultAllocator@@@@@Z")));
    if (!target) return;
    static const wchar_t* classes[] = { L"BlueprintGeneratedClass", L"AnimBlueprintGeneratedClass", L"WidgetBlueprintGeneratedClass" };
    for (const wchar_t* cn : classes) {
        UClass* c = FindClass(cn); UObject* cdo = c ? c->GetDefaultObject(true) : nullptr; if (!cdo) continue;
        void** vt = *reinterpret_cast<void***>(cdo);
        for (int k = 0; k < 400; ++k) {
            MEMORY_BASIC_INFORMATION mt{}; if (!vt[k] || !VirtualQuery(vt[k], &mt, sizeof(mt)) || !(mt.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE | PAGE_EXECUTE_READWRITE))) break;
            // la entrada puede apuntar ya al gancho del plugin protector (DNLBlueprintGuard): se reconoce por la misma posición
            if (RealFn(vt[k]) == target || k == 86) {
                DWORD old; VirtualProtect(vt + k, sizeof(void*), PAGE_READWRITE, &old); vt[k] = reinterpret_cast<void*>(&NoRecompileHook); VirtualProtect(vt + k, sizeof(void*), old, &old);
                ++gNoRecompileSlots; break;
            }
        }
    }
}
// FBlueprintEditorUtils::RegenerateBlueprintClass lleva la misma comprobación de bRecompileOnLoad en línea (no llama a
// ShouldRegenerateBlueprint): en UnrealEd+0x97DC6E «test byte [rbx+60h],1; je 0x97E4CC». En el importador ese «je» pasa a «jmp»
// para que ningún Blueprint (tampoco los padres del DevKit con grafos) se regenere y cambie sus funciones mientras se blanquea.
static bool gNoRegenInline = false;
static void PatchNoRegenerateInline() {
    if (gNoRegenInline) return;
    uint8_t* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(L"UE4Editor-UnrealEd.dll")); if (!base) return;
    uint8_t* p = base + 0x97DC6E;
    static const uint8_t expect[] = { 0xF6, 0x43, 0x60, 0x01, 0x0F, 0x84 };
    if (memcmp(p, expect, sizeof(expect)) != 0) { if (gLog) fwprintf(gLog, L"   aviso: RegenerateBlueprintClass no coincide; sin parche\n"); return; }
    uint8_t* je = p + 4; int32_t rel = *reinterpret_cast<int32_t*>(je + 2);
    DWORD old; VirtualProtect(je, 6, PAGE_EXECUTE_READWRITE, &old);
    je[0] = 0xE9; *reinterpret_cast<int32_t*>(je + 1) = rel + 1; je[5] = 0x90;
    VirtualProtect(je, 6, old, &old); FlushInstructionCache(GetCurrentProcess(), je, 6);
    gNoRegenInline = true;
}
static void MarkNoRecompileOnLoad(UObject* bp) {
    UProperty* p = Prop(bp, L"bRecompileOnLoad");
    if (!p) { fwprintf(gLog, L"   aviso: sin bRecompileOnLoad\n"); return; }
    const uint8_t* bpm = reinterpret_cast<const uint8_t*>(p) + 0xA8;
    static bool logged = false;
    if (!logged) { fwprintf(gLog, L"   bRecompileOnLoad: offset 0x%X + %d, máscara 0x%02X\n", p->GetOffset_ForDebug(), bpm[1], bpm[2]); logged = true; }
    SetBool(bp, L"bRecompileOnLoad", false);
}

static int GetIntProp(UObject* o, const wchar_t* n, int def) { UProperty* p = Prop(o, n); return p ? *reinterpret_cast<int32_t*>(reinterpret_cast<char*>(o) + p->GetOffset_ForDebug()) : def; }
static void SetIntProp(UObject* o, const wchar_t* n, int v) { UProperty* p = Prop(o, n); if (p) *reinterpret_cast<int32_t*>(reinterpret_cast<char*>(o) + p->GetOffset_ForDebug()) = v; }
struct TArrayPtr { UObject** Data; int32_t Num; int32_t Max; };
static TArrayPtr* ArrProp(UObject* o, const wchar_t* n) { UProperty* p = Prop(o, n); return p ? reinterpret_cast<TArrayPtr*>(reinterpret_cast<char*>(o) + p->GetOffset_ForDebug()) : nullptr; }
static bool FixSoundCue(UObject* cue) {
    UObject* first = GetObj(cue, L"FirstNode"); TArrayPtr* all = ArrProp(cue, L"AllNodes");
    if (!all) { fwprintf(gLog, L"   SoundCue sin AllNodes\n"); return false; }
    // SoundCueGraph no es UPROPERTY (se serializa a mano): campo en +0xD8, el mismo que lee USoundCue::PostLoad
    UObject** graphField = reinterpret_cast<UObject**>(reinterpret_cast<char*>(cue) + 0xD8);
    if (*graphField) return true;                                                     // ya tiene grafo
    // recorrido en anchura desde FirstNode: nodos únicos y su profundidad
    static UObject* nodes[1024]; static int depth[1024]; int n = 0;
    if (first) { nodes[n] = first; depth[n++] = 0; }
    for (int i = 0; i < n; ++i) {
        TArrayPtr* ch = ArrProp(nodes[i], L"ChildNodes"); if (!ch) continue;
        for (int k = 0; k < ch->Num && n < 1024; ++k) {
            UObject* c = ch->Data[k]; if (!c) continue;
            bool seen = false; for (int j = 0; j < n && !seen; ++j) seen = nodes[j] == c;
            if (!seen) { nodes[n] = c; depth[n++] = depth[i] + 1; }
        }
    }
    if (all->Num == 0 && n > 0) {
        all->Data = reinterpret_cast<UObject**>(FMemory::Malloc(sizeof(UObject*) * n, 0));
        for (int i = 0; i < n; ++i) all->Data[i] = nodes[i];
        all->Num = all->Max = n;
    }
    USoundCue* sc = reinterpret_cast<USoundCue*>(cue);
    sc->CreateGraph();
    UObject* graph = *graphField;
    if (!graph) { fwprintf(gLog, L"   CreateGraph no creó el grafo\n"); return false; }
    for (int i = 0; i < n; ++i) sc->SetupSoundNode(reinterpret_cast<USoundNode*>(nodes[i]), false);   // GraphNode nulo en todos
    sc->LinkGraphNodesFromSoundNodes();
    // posiciones: cada nodo de grafo (UEdGraph::Nodes) apunta a su nodo de sonido (USoundCueGraphNode::SoundNode)
    TArrayPtr* gn = ArrProp(graph, L"Nodes"); int rowAt[64] = { 0 }, placed = 0;
    for (int k = 0; gn && k < gn->Num; ++k) {
        UObject* g = gn->Data[k]; UObject* s = g ? GetObj(g, L"SoundNode") : nullptr; if (!s) continue;
        int d = 0; for (int i = 0; i < n; ++i) if (nodes[i] == s) { d = depth[i] < 63 ? depth[i] : 63; break; }
        SetIntProp(g, L"NodePosX", -300 * (d + 1)); SetIntProp(g, L"NodePosY", 140 * rowAt[d]++); ++placed;
    }
    fwprintf(gLog, L"   grafo del SoundCue: %d nodos de sonido, %d nodos de grafo colocados\n", n, placed);
    return placed == n;
}

static const uint32_t PKG_FilterEditorOnly = 0x80000000u;
// UPackage::PackageFlags en +0x7C (hallado comparando un paquete cocinado, que vale exactamente 0x80000000, con uno de editor).
static const int gPkgFlagsOff = 0x7C / 4;
// Clases de monstruo precargadas para el próximo mapa. Los SnMonsterSpawnPoint las cargan por referencia blanda mientras se
// carga el mapa y usan la malla antes de que esté leída (LODModels vacío -> fallo en RecalcRequiredBones). Se guardan en
// UWorld::ExtraReferencedObjects: así son dependencias duras del mapa y el editor las carga antes que los puntos de aparición.
static UObject* gPre[256]; static int gPreN = 0;
static void AddExtraReferences(UObject* world) {
    if (!gPreN) return;
    TArrayPtr* arr = ArrProp(world, L"ExtraReferencedObjects");
    if (!arr) { fwprintf(gLog, L"   aviso: World sin ExtraReferencedObjects\n"); gPreN = 0; return; }
    int add = 0; UObject* tmp[512]; int n = 0;
    for (int i = 0; i < arr->Num && n < 512; ++i) tmp[n++] = arr->Data[i];
    for (int k = 0; k < gPreN && n < 512; ++k) { bool dup = false; for (int i = 0; i < n; ++i) dup |= tmp[i] == gPre[k]; if (!dup) { tmp[n++] = gPre[k]; ++add; } }
    UObject** data = reinterpret_cast<UObject**>(FMemory::Malloc(sizeof(UObject*) * (n ? n : 1), 0));
    for (int i = 0; i < n; ++i) data[i] = tmp[i];
    arr->Data = data; arr->Num = arr->Max = n;                 // el búfer viejo se abandona (proceso de corta vida)
    fwprintf(gLog, L"   referencias duras añadidas al mapa: %d\n", add); gPreN = 0;
}
// --- Terreno (landscape) ------------------------------------------------------------------------------------------------
// El terreno cocinado no trae los datos de editor: fuente de las texturas de alturas/pesos ni CollisionHeightData. Al cargar,
// ULandscapeHeightfieldCollisionComponent::PostLoad recocina la colisión desde CollisionHeightData (vacío) y falla.
// 1) PatchLandscapeCook: en el importador, la virtual CookCollisionData (entrada 0x7F0/8 de la tabla) devuelve false.
// 2) landtex: fuente BGRA8 con todos sus mips para cada Texture2D del mapa (FTextureSource::Init en UTexture+0x38).
// 3) landheight: ULandscapeComponent::InitHeightmapData(alturas, true): textura de alturas con fuente + colisión.
// 4) UpdateCollisionLayerData en cada componente (capa dominante de la colisión, desde los pesos).
static bool CookStub(void*, ...) { return false; }
static bool gLandCookPatched = false;
static void PatchLandscapeCook() {
    if (gLandCookPatched) return;
    UClass* c = FindClass(L"LandscapeHeightfieldCollisionComponent"); UObject* cdo = c ? c->GetDefaultObject(true) : nullptr; if (!cdo) return;
    void** vt = *reinterpret_cast<void***>(cdo); const int slot = 0x7F0 / 8;
    MEMORY_BASIC_INFORMATION mt{}; if (!VirtualQuery(vt[slot], &mt, sizeof(mt)) || !(mt.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE | PAGE_EXECUTE_READWRITE))) return;
    DWORD old; VirtualProtect(vt + slot, sizeof(void*), PAGE_READWRITE, &old); vt[slot] = reinterpret_cast<void*>(&CookStub); VirtualProtect(vt + slot, sizeof(void*), old, &old);
    gLandCookPatched = true;
}
struct TArrayBytes { char* Data; int32_t Num; int32_t Max; };
struct LandTex { wchar_t path[512]; wchar_t raw[512]; int w, h, mips; };
struct LandHeight { wchar_t path[512]; wchar_t raw[512]; int verts; };
static LandTex* gLandTex = nullptr; static int gLandTexN = 0;
static LandHeight* gLandH = nullptr; static int gLandHN = 0;
struct LandCol { wchar_t path[512]; int count; };
static LandCol* gLandCol = nullptr; static int gLandColN = 0;
static void* ReadFileAll(const wchar_t* f, size_t* n) {
    FILE* fp = nullptr; _wfopen_s(&fp, f, L"rb"); if (!fp) return nullptr;
    fseek(fp, 0, SEEK_END); long sz = ftell(fp); fseek(fp, 0, SEEK_SET);
    void* d = FMemory::Malloc(sz ? sz : 1, 0); fread(d, 1, sz, fp); fclose(fp); *n = (size_t)sz; return d;
}
static void ApplyLandscape() {
    if (!gLandTexN && !gLandHN) return;
    typedef void (*SrcInitFn)(void* src, int sx, int sy, int slices, int mips, int fmt, const uint8_t* data);
    typedef void (*InitHMFn)(void* comp, TArrayBytes* heights, bool updateCollision);
    typedef void (*UpdLayerFn)(void* comp);
    HMODULE eng = GetModuleHandleW(L"UE4Editor-Engine.dll");
    SrcInitFn srcInit = reinterpret_cast<SrcInitFn>(GetProcAddress(eng, "?Init@FTextureSource@@QEAAXHHHHW4ETextureSourceFormat@@PEBE@Z"));
    InitHMFn initHM = reinterpret_cast<InitHMFn>(GetProcAddress(eng, "?InitHeightmapData@ULandscapeComponent@@QEAAXAEAV?$TArray@VFColor@@VFDefaultAllocator@@@@_N@Z"));
    UpdLayerFn updLayer = reinterpret_cast<UpdLayerFn>(GetProcAddress(eng, "?UpdateCollisionLayerData@ULandscapeComponent@@QEAAXXZ"));
    if (!srcInit || !initHM || !updLayer) { fwprintf(gLog, L"   terreno: faltan funciones exportadas\n"); return; }
    UClass* objC = FindClass(L"Object"); int texOk = 0, hOk = 0, miss = 0;
    for (int i = 0; i < gLandTexN; ++i) {
        UObject* t = StaticFindObject(objC, nullptr, gLandTex[i].path, false);
        size_t n = 0; void* d = t ? ReadFileAll(gLandTex[i].raw, &n) : nullptr;
        if (!t || !d) { ++miss; if (miss < 10) fwprintf(gLog, L"   terreno: no se encuentra %ls\n", gLandTex[i].path); continue; }
        srcInit(reinterpret_cast<char*>(t) + 0x38, gLandTex[i].w, gLandTex[i].h, 1, gLandTex[i].mips, 2 /*TSF_BGRA8*/, reinterpret_cast<const uint8_t*>(d));
        t->PostEditChange(); ++texOk;
    }
    // CollisionHeightData (FWordBulkData en +0x760 del componente de colisión) viene vacío en el cocinado y
    // UpdateCollisionHeightData lo escribe sin reasignarlo cuando el tamaño de colisión ya coincide: se reserva antes.
    typedef void* (*BulkLockFn)(void* bulk, uint32_t flags); typedef void* (*BulkReallocFn)(void* bulk, int32_t count); typedef void (*BulkUnlockFn)(const void* bulk);
    HMODULE cuo = GetModuleHandleW(L"UE4Editor-CoreUObject.dll");
    BulkLockFn bLock = reinterpret_cast<BulkLockFn>(GetProcAddress(cuo, "?Lock@FUntypedBulkData@@QEAAPEAXI@Z"));
    BulkReallocFn bRealloc = reinterpret_cast<BulkReallocFn>(GetProcAddress(cuo, "?Realloc@FUntypedBulkData@@QEAAPEAXH@Z"));
    BulkUnlockFn bUnlock = reinterpret_cast<BulkUnlockFn>(GetProcAddress(cuo, "?Unlock@FUntypedBulkData@@QEBAXXZ"));
    int colOk = 0;
    for (int i = 0; i < gLandColN && bLock && bRealloc && bUnlock; ++i) {
        UObject* hc = StaticFindObject(objC, nullptr, gLandCol[i].path, false); if (!hc) continue;
        void* bulk = reinterpret_cast<char*>(hc) + 0x760;
        bLock(bulk, 2 /*LOCK_READ_WRITE*/); void* p = bRealloc(bulk, gLandCol[i].count);
        if (p) memset(p, 0, (size_t)gLandCol[i].count * 2); bUnlock(bulk); ++colOk;
    }
    fwprintf(gLog, L"   terreno: %d buffers de alturas de colisión reservados\n", colOk); fflush(gLog);
    for (int i = 0; i < gLandHN; ++i) {
        UObject* c = StaticFindObject(objC, nullptr, gLandH[i].path, false);
        size_t n = 0; void* d = c ? ReadFileAll(gLandH[i].raw, &n) : nullptr;
        if (!c || !d || n != (size_t)gLandH[i].verts * gLandH[i].verts * 4) { ++miss; if (miss < 10) fwprintf(gLog, L"   terreno: componente %ls no válido\n", gLandH[i].path); continue; }
        TArrayBytes arr; arr.Data = reinterpret_cast<char*>(d); arr.Num = arr.Max = gLandH[i].verts * gLandH[i].verts;
        initHM(c, &arr, true); ++hOk;
    }
    int layerOk = 0;   // UpdateCollisionLayerData (DominantLayerData) queda pendiente: sin ella la colisión usa el material físico por defecto
    (void)updLayer;
    fwprintf(gLog, L"   terreno: %d texturas con fuente, %d componentes con alturas y colisión, %d capas de colisión, %d no encontrados\n", texOk, hOk, layerOk, miss);
    fflush(gLog); gLandTexN = gLandHN = gLandColN = 0;
}
static void Launder(const wchar_t* pkgPath, const wchar_t* asset) {
    wchar_t file[1024]; PackageFile(file, 1024, pkgPath, false);
    { wchar_t mapFile[1024]; PackageFile(mapFile, 1024, pkgPath, true);                  // mapas: .umap
      if (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(mapFile) != INVALID_FILE_ATTRIBUTES) wcsncpy_s(file, mapFile, _TRUNCATE); }
    const bool trace = GetEnvironmentVariableW(L"DNLSHARD_TRACE", nullptr, 0) > 0;
    if (trace) { fwprintf(gLog, L"   [traza] cargando %ls\n", pkgPath); fflush(gLog); }
    UPackage* pkg = LoadPackage(nullptr, pkgPath, 0);
    if (trace) { fwprintf(gLog, L"   [traza] cargado (%p)\n", (void*)pkg); fflush(gLog); }
    UObject* obj = pkg ? StaticFindObject(FindClass(L"Object"), reinterpret_cast<UObject*>(pkg), asset, false) : nullptr;
    if (!obj) { ++gFail; fwprintf(gLog, L"FALLO launder %ls: no carga\n", pkgPath); fflush(gLog); return; }
    uint32_t* w = reinterpret_cast<uint32_t*>(pkg);
    if (!(w[gPkgFlagsOff] & PKG_FilterEditorOnly)) { ++gSkip; return; }   // ya blanqueado en una pasada anterior (reanudable)
    { UClass* c = ClassOf(obj); if (c == FindClass(L"Blueprint") || c == FindClass(L"AnimBlueprint") || c == FindClass(L"WidgetBlueprint")) {
        MarkNoRecompileOnLoad(obj);
        if (trace) {   // diagnóstico: tamaño de Script (TArray<uint8>) de UserConstructionScript tras cargar; se busca el TArray plausible
            UObject* gc = GetObj(obj, L"GeneratedClass");
            UObject* fn = gc ? StaticFindObject(FindClass(L"Function"), gc, L"UserConstructionScript", false) : nullptr;
            fwprintf(gLog, L"   [traza] GeneratedClass %p UCS %p\n", (void*)gc, (void*)fn);
            if (fn) for (int o = 0x30; o <= 0x90; o += 8) { int32_t* a = reinterpret_cast<int32_t*>(reinterpret_cast<char*>(fn) + o);
                fwprintf(gLog, L"      +0x%02X: %p num=%d max=%d\n", o, *reinterpret_cast<void**>(a), a[2], a[3]); }
        } } }
    if (ClassOf(obj) == FindClass(L"World")) { AddExtraReferences(obj); ApplyLandscape(); }
    if (ClassOf(obj) == FindClass(L"SoundCue") && !FixSoundCue(obj)) { ++gFail; fwprintf(gLog, L"FALLO launder %ls: no se pudo crear el grafo del SoundCue\n", pkgPath); fflush(gLog); return; }
    if (trace) { fwprintf(gLog, L"   [traza] guardando\n"); fflush(gLog); }
    w[gPkgFlagsOff] &= ~PKG_FilterEditorOnly;
    reinterpret_cast<const UObjectBaseUtility*>(obj)->MarkPackageDirty();
    FDateTime t = { 0 };
    bool saved = UPackage::SavePackage(pkg, obj, (EObjectFlags)0x2, file, reinterpret_cast<FOutputDevice*>(GWarn), nullptr, false, true, 0u, nullptr, t);
    if (saved) { ++gOk; fwprintf(gLog, L"OK launder "); Name(obj); fwprintf(gLog, L" [%ls]\n", L""); }
    else { ++gFail; fwprintf(gLog, L"FALLO launder %ls: no se pudo guardar\n", pkgPath); }
    fflush(gLog);
}

// "meshmat <-> <pkg> <asset> <mat0|mat1|...>": rellena las ranuras de material de una malla importada (en el orden de sus
// secciones, que es el del psk/FBX) con los materiales del juego, y guarda. '-' deja la ranura vacía.
//   StaticMesh::Materials   TArray<UMaterialInterface*>
//   SkeletalMesh::Materials TArray<FSkeletalMaterial { UMaterialInterface*; bool bEnableShadowCasting; }>  (16 bytes en 4.5)
struct TArrayRaw { char* Data; int32_t Num; int32_t Max; };
static void MeshMat(const wchar_t* pkgPath, const wchar_t* asset, wchar_t* list) {
    wchar_t file[1024]; PackageFile(file, 1024, pkgPath, false);
    UPackage* pkg = LoadPackage(nullptr, pkgPath, 0);
    UObject* mesh = pkg ? StaticFindObject(FindClass(L"Object"), reinterpret_cast<UObject*>(pkg), asset, false) : nullptr;
    if (!mesh) { ++gFail; fwprintf(gLog, L"FALLO meshmat %ls: no carga\n", pkgPath); fflush(gLog); return; }
    bool skeletal = ClassOf(mesh) == FindClass(L"SkeletalMesh");
    UProperty* p = Prop(mesh, L"Materials");
    if (!p) { ++gFail; fwprintf(gLog, L"FALLO meshmat %ls: sin propiedad Materials\n", pkgPath); fflush(gLog); return; }
    TArrayRaw* arr = reinterpret_cast<TArrayRaw*>(reinterpret_cast<char*>(mesh) + p->GetOffset_ForDebug());
    const int stride = skeletal ? 16 : 8;
    wchar_t* mats[256]; int n = 0;
    for (wchar_t* c = list; c && n < 256; ) { wchar_t* bar = wcschr(c, L'|'); if (bar) *bar = 0; mats[n++] = c; c = bar ? bar + 1 : nullptr; }
    if (arr->Num != n) { ++gFail; fwprintf(gLog, L"FALLO meshmat %ls: la malla tiene %d ranuras y el juego %d\n", pkgPath, arr->Num, n); fflush(gLog); return; }
    if (skeletal)                                                   // comprobación del tamaño de FSkeletalMaterial: bEnableShadowCasting (por defecto 1) en +8
        for (int k = 0; k < n; ++k) if (arr->Data[k * stride + 8] != 1) { ++gFail; fwprintf(gLog, L"FALLO meshmat %ls: FSkeletalMaterial no tiene la forma esperada\n", pkgPath); fflush(gLog); return; }
    int set = 0, missing = 0;
    for (int k = 0; k < n; ++k) {
        if (!wcscmp(mats[k], L"-")) continue;
        UObject* m = LoadByPath(mats[k]);
        if (!m) { ++missing; fwprintf(gLog, L"   ranura %d: no se encuentra %ls\n", k, mats[k]); continue; }
        *reinterpret_cast<UObject**>(arr->Data + k * stride) = m; ++set;
    }
    reinterpret_cast<const UObjectBaseUtility*>(mesh)->MarkPackageDirty();
    FDateTime t = { 0 };
    bool saved = UPackage::SavePackage(pkg, mesh, (EObjectFlags)0x2, file, reinterpret_cast<FOutputDevice*>(GWarn), nullptr, false, true, 0u, nullptr, t);
    if (saved) { ++gOk; fwprintf(gLog, L"OK meshmat "); Name(mesh); fwprintf(gLog, L" [%d/%d ranuras, %d sin material]\n", set, n, missing); }
    else { ++gFail; fwprintf(gLog, L"FALLO meshmat %ls: no se pudo guardar\n", pkgPath); }
    fflush(gLog);
}

// "texprops <-> <pkg> <asset> Prop=valor;Prop=valor": ajustes de la textura tal como están en el juego.
//   Bool: 0/1 · Byte con enum: nombre del valor (TC_Normalmap) resuelto con UEnum::FindEnumIndex · Byte sin enum: número · Int: iN
static void TexProps(const wchar_t* pkgPath, const wchar_t* asset, wchar_t* list) {
    wchar_t file[1024]; PackageFile(file, 1024, pkgPath, false);
    UPackage* pkg = LoadPackage(nullptr, pkgPath, 0);
    UObject* tex = pkg ? StaticFindObject(FindClass(L"Object"), reinterpret_cast<UObject*>(pkg), asset, false) : nullptr;
    if (!tex) { ++gFail; fwprintf(gLog, L"FALLO texprops %ls: no carga\n", pkgPath); fflush(gLog); return; }
    UClass* boolC = FindClass(L"BoolProperty"); UClass* byteC = FindClass(L"ByteProperty"); UClass* intC = FindClass(L"IntProperty");
    int set = 0, bad = 0;
    for (wchar_t* c = list; c && *c; ) {
        wchar_t* semi = wcschr(c, L';'); if (semi) *semi = 0;
        wchar_t* eq = wcschr(c, L'=');
        if (eq) {
            *eq = 0; const wchar_t* name = c; const wchar_t* val = eq + 1;
            UProperty* p = Prop(tex, name); UClass* pc = ClassOf(p);
            char* addr = p ? reinterpret_cast<char*>(tex) + p->GetOffset_ForDebug() : nullptr;
            bool ok = false;
            if (p && pc == boolC) ok = SetBool(tex, name, wcscmp(val, L"0") != 0);
            else if (p && pc == intC && val[0] == L'i') { *reinterpret_cast<int32_t*>(addr) = _wtoi(val + 1); ok = true; }
            else if (p && pc == byteC) {
                UEnum* en = *reinterpret_cast<UEnum**>(reinterpret_cast<char*>(p) + 0xA8);     // UByteProperty::Enum
                if (val[0] >= L'0' && val[0] <= L'9') { *reinterpret_cast<uint8_t*>(addr) = (uint8_t)_wtoi(val); ok = true; }
                else if (en) { int idx = en->FindEnumIndex(FName(val, FNAME_Add, true)); if (idx >= 0) { *reinterpret_cast<uint8_t*>(addr) = (uint8_t)idx; ok = true; } }
            }
            if (ok) ++set; else { ++bad; fwprintf(gLog, L"   %ls: no se pudo poner %ls=%ls\n", asset, name, val); }
        }
        c = semi ? semi + 1 : nullptr;
    }
    tex->PostEditChange();                                          // recomprime con los ajustes del juego
    reinterpret_cast<const UObjectBaseUtility*>(tex)->MarkPackageDirty();
    FDateTime t = { 0 };
    bool saved = UPackage::SavePackage(pkg, tex, (EObjectFlags)0x2, file, reinterpret_cast<FOutputDevice*>(GWarn), nullptr, false, true, 0u, nullptr, t);
    if (saved && !bad) { ++gOk; fwprintf(gLog, L"OK texprops "); Name(tex); fwprintf(gLog, L" [%d ajustes]\n", set); }
    else { ++gFail; fwprintf(gLog, L"FALLO texprops %ls: guardado=%d, ajustes fallidos %d\n", pkgPath, saved ? 1 : 0, bad); }
    fflush(gLog);
}

// "resave <-> <pkg> <asset>": carga y vuelve a guardar un paquete de editor tal cual (prueba de qué hace el editor al cargarlo).
static void Resave(const wchar_t* pkgPath, const wchar_t* asset) {
    wchar_t file[1024]; PackageFile(file, 1024, pkgPath, false);
    UPackage* pkg = LoadPackage(nullptr, pkgPath, 0);
    UObject* obj = pkg ? StaticFindObject(FindClass(L"Object"), reinterpret_cast<UObject*>(pkg), asset, false) : nullptr;
    if (!obj) { ++gFail; fwprintf(gLog, L"FALLO resave %ls: no carga\n", pkgPath); fflush(gLog); return; }
    // no se toca el original: se guarda aparte, con extensión válida (el motor convierte el nombre de fichero en ruta de paquete)
    wchar_t outFile[1100]; CreateDirectoryW(L"..\\..\\..\\Game\\Saved\\ShardImport\\resave", nullptr);
    swprintf(outFile, 1100, L"..\\..\\..\\Game\\Saved\\ShardImport\\resave\\%ls.uasset", asset);
    { wchar_t mapFile[1024]; PackageFile(mapFile, 1024, pkgPath, true);           // mapas: el motor exige extensión .umap
      if (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(mapFile) != INVALID_FILE_ATTRIBUTES) {
          CreateDirectoryW(L"..\\..\\..\\Game\\Saved\\ShardImport\\resave", nullptr);
          swprintf(outFile, 1100, L"..\\..\\..\\Game\\Saved\\ShardImport\\resave\\%ls.umap", asset); } }
    FDateTime t = { 0 };
    bool saved = UPackage::SavePackage(pkg, obj, (EObjectFlags)0x2, outFile, reinterpret_cast<FOutputDevice*>(GWarn), nullptr, false, true, 0u, nullptr, t);
    if (saved) { ++gOk; fwprintf(gLog, L"OK resave "); Name(obj); fwprintf(gLog, L" -> %ls\n", outFile); } else { ++gFail; fwprintf(gLog, L"FALLO resave %ls\n", pkgPath); }
    fflush(gLog);
}

// "bpprep <-> <pkg> <BP> <var1|var2|...>": convierte un Blueprint blanqueado SIN lógica propia en un Blueprint normal:
// NewVariables (variables propias de la clase generada), grafo UserConstructionScript con su nodo de entrada, EventGraph vacío,
// sin la marca de «generado autoritativo», compilado con el compilador del editor y guardado.
// FBPVariableDescription (0xD0): VarName +0, VarGuid +0xC, VarType +0x20 (FEdGraphPinType), FriendlyName +0x78, Category +0x88,
// PropertyFlags +0x98, RepNotifyFunc +0xA0, MetaDataArray +0xB0, DefaultValue +0xC0. UBlueprint: NewVariables +0x158,
// UbergraphPages +0xD0, FunctionGraphs +0xE0.
struct FStringRaw { wchar_t* Data; int32_t Num; int32_t Max; };
static void SetFStr(void* at, const wchar_t* s) {
    FStringRaw* f = reinterpret_cast<FStringRaw*>(at); int n = (int)wcslen(s) + 1;
    f->Data = reinterpret_cast<wchar_t*>(FMemory::Malloc(sizeof(wchar_t) * n, 0)); wcscpy_s(f->Data, n, s); f->Num = f->Max = n;
}
// Busca un símbolo exportado en los módulos del editor (cada función está exportada por un solo módulo).
static FARPROC FindExport(const char* sym) {
    static const wchar_t* mods[] = { L"UE4Editor-Core.dll", L"UE4Editor-CoreUObject.dll", L"UE4Editor-Engine.dll", L"UE4Editor-UnrealEd.dll",
                                     L"UE4Editor-BlueprintGraph.dll", L"UE4Editor-Kismet.dll", L"UE4Editor-KismetCompiler.dll", L"UE4Editor-AnimGraph.dll" };
    for (const wchar_t* m : mods) { HMODULE h = GetModuleHandleW(m); if (!h) continue; FARPROC p = GetProcAddress(h, sym); if (p) return p; }
    return nullptr;
}
// ---- Grafos reconstruidos desde el bytecode ---------------------------------------------------------------------------------
// Fichero de especificación (UTF-8, TSV) generado por kismet_graph.py; se aplica en bpprep antes de compilar:
//   G <gid> uber|ucs                        grafo existente (EventGraph / UserConstructionScript); nodos <gid>.entry
//   G <gid> func <Nombre> self|parent       grafo de función nuevo con sus terminales (firma de la clase propia o del padre);
//                                            nodos <gid>.entry y <gid>.result
//   N <id> <gid> <ClaseNodo> <x> <y>        crea el nodo
//   P <id> <Propiedad> <texto>              ImportText en una propiedad del nodo (FMemberReference, clases, nombres...)
//   F <id> <ruta de clase> <función>        SetFromFunction (K2Node_CallFunction y derivados)
//   A <id>                                  AllocateDefaultPins y AddNode
//   D <id> <pin> <valor>                    valor por defecto del pin
//   O <id> <pin> <ruta de objeto>           objeto por defecto del pin
//   L <id> <pin> <id2> <pin2>               conexión (TryCreateConnection)
// Grafos de animación:
//   G <gid> anim <Nombre>                   AnimationGraph nuevo en FunctionGraphs
//   Y <gid> <dueño> <ClaseGrafo> <ClaseEsquema> <Nombre> <propiedad>   subgrafo del nodo <dueño> (máquina, estado o transición)
//   Q <id> <propiedad> <id2>                propiedad de objeto de un nodo o grafo apuntando a otro nodo o grafo
//   U <id> <32 hex>                         NodeGuid (el compilador nombra con él la propiedad del nodo de animación)
//   E <id> <pin> <id2> <pin2>               enlace directo de pines (MakeLinkTo); @out / @in = primer pin de salida / entrada
//   W <transición> <estado origen> <estado destino>   UAnimStateTransitionNode::CreateConnections
static bool gAnimGraphBuilt = false;
static UObject* ObjByPath(const wchar_t* path) {
    if (!wcsncmp(path, L"/Game/", 6)) return LoadByPath(path);
    const wchar_t* dot = wcsrchr(path, L'.'); const wchar_t* nm = dot ? dot + 1 : path;
    UObject* o = reinterpret_cast<UObject*>(FindClass(nm));
    if (!o) o = StaticFindObject(FindClass(L"Object"), ANY_PACKAGE, nm, false);
    return o;
}
typedef const wchar_t* (*ImportTextFn)(const UProperty* self, const wchar_t* buf, void* data, int portFlags, UObject* owner, void* err);
static int gAllocSlot = -1, gSetFromSlot = -1;
struct SpecNode { wchar_t id[192]; UObject* n; };
static UObject* PinOf(UObject* node, const wchar_t* name) {
    typedef UObject* (*FindPinFn)(const UObject* node, const FStringRaw& name);
    static FindPinFn findPin = nullptr; if (!findPin) findPin = reinterpret_cast<FindPinFn>(FindExport("?FindPin@UEdGraphNode@@QEBAPEAVUEdGraphPin@@AEBVFString@@@Z"));
    FStringRaw s{ const_cast<wchar_t*>(name), (int32_t)wcslen(name) + 1, (int32_t)wcslen(name) + 1 };
    return (findPin && node) ? findPin(node, s) : nullptr;
}
// Pin por nombre, o el primero de una dirección con @out / @in (EGPD_Input = 0, EGPD_Output = 1).
static UObject* PinOrDir(UObject* node, const wchar_t* name) {
    if (wcscmp(name, L"@out") && wcscmp(name, L"@in")) return PinOf(node, name);
    int want = !wcscmp(name, L"@out") ? 1 : 0; TArrayPtr* pins = ArrProp(node, L"Pins");
    for (int i = 0; pins && i < pins->Num; ++i) {
        UObject* p = pins->Data[i]; UProperty* pd = Prop(p, L"Direction");
        if (pd && reinterpret_cast<uint8_t*>(p)[pd->GetOffset_ForDebug()] == want) return p;
    }
    return nullptr;
}
static void AppendPtr(TArrayPtr* a, UObject* v) {
    UObject** d = reinterpret_cast<UObject**>(FMemory::Malloc(sizeof(UObject*) * (a->Num + 1), 0));
    for (int i = 0; i < a->Num; ++i) d[i] = a->Data[i];
    d[a->Num] = v; a->Data = d; a->Num = a->Max = a->Num + 1;
}
static void LogPins(const wchar_t* id, UObject* node) {
    TArrayPtr* pins = ArrProp(node, L"Pins"); if (!pins) return;
    fwprintf(gLog, L"      pines %ls:", id);
    for (int i = 0; i < pins->Num; ++i) {
        UObject* p = pins->Data[i]; UProperty* pn = Prop(p, L"PinName"); UProperty* pd = Prop(p, L"Direction");
        FStringRaw* s = pn ? reinterpret_cast<FStringRaw*>(reinterpret_cast<char*>(p) + pn->GetOffset_ForDebug()) : nullptr;
        int dir = pd ? reinterpret_cast<uint8_t*>(p)[pd->GetOffset_ForDebug()] : -1;
        fwprintf(gLog, L" %ls%ls", dir == 1 ? L">" : L"<", s && s->Data ? s->Data : L"?");
    }
    fwprintf(gLog, L"\n");
}
// Pines editables (UserDefinedPins) a partir de los parámetros de la función compilada. outputs=false: entradas de la función
// (salidas del nodo de entrada / parámetros de un evento propio); outputs=true: salidas (entradas del nodo de resultado).
static int AddUserPinsFromFunction(UObject* node, UObject* fn, bool outputs, const void* schema) {
    typedef bool (*ConvFn)(const void* schema, const void* p, void* pinType);
    typedef UObject* (*CreatePinFn)(UObject* node, const FStringRaw& name, const void* pinType);
    ConvFn conv = reinterpret_cast<ConvFn>(FindExport("?ConvertPropertyToPinType@UEdGraphSchema_K2@@QEBA_NPEBVUProperty@@AEAUFEdGraphPinType@@@Z"));
    CreatePinFn create = reinterpret_cast<CreatePinFn>(FindExport("?CreateUserDefinedPin@UK2Node_EditablePinBase@@QEAAPEAVUEdGraphPin@@AEBVFString@@AEBUFEdGraphPinType@@@Z"));
    if (!conv || !create || !fn) return -1;
    int n = 0;
    for (char* p = *reinterpret_cast<char**>(reinterpret_cast<char*>(fn) + 0x70); p; p = *reinterpret_cast<char**>(p + 0x68)) {
        uint64_t fl = *reinterpret_cast<uint64_t*>(p + 0x48); if (!(fl & 0x80)) continue;                // CPF_Parm
        bool isOut = (fl & 0x400) || ((fl & 0x100) && !(fl & 0x8000000));                                 // Return, o Out sin Reference
        if (isOut != outputs) continue;
        FString pn = reinterpret_cast<const UObjectBaseUtility*>(p)->GetPathName(nullptr); if (!pn.Data) continue;
        const wchar_t* sn = pn.Data; for (const wchar_t* c = pn.Data; *c; ++c) if (*c == L'.' || *c == L':') sn = c + 1;
        char* t = reinterpret_cast<char*>(FMemory::Malloc(0x58, 0)); memset(t, 0, 0x58);                  // FEdGraphPinType
        conv(schema, p, t);
        FStringRaw nm{ const_cast<wchar_t*>(sn), (int32_t)wcslen(sn) + 1, (int32_t)wcslen(sn) + 1 };
        create(node, nm, t); ++n; FMemory::Free(pn.Data);
    }
    return n;
}
// Valor por defecto de un pin de enumerado: el bytecode trae el índice y el pin necesita el nombre de la entrada.
static bool EnumDefaultFromIndex(UObject* pin, const wchar_t* value, wchar_t* out, size_t outN) {
    for (const wchar_t* c = value; *c; ++c) if (*c < L'0' || *c > L'9') return false;
    UProperty* pt = Prop(pin, L"PinType"); if (!pt || !*value) return false;
    char* type = reinterpret_cast<char*>(pin) + pt->GetOffset_ForDebug();
    FStringRaw* cat = reinterpret_cast<FStringRaw*>(type); if (!cat->Data || wcscmp(cat->Data, L"byte")) return false;
    UObject* st = StaticFindObject(FindClass(L"ScriptStruct"), ANY_PACKAGE, L"EdGraphPinType", false);
    UProperty* so = st ? reinterpret_cast<UStruct*>(st)->FindPropertyByName(FName(L"PinSubCategoryObject", FNAME_Find, true)) : nullptr; if (!so) return false;
    typedef UObject* (*WeakGetFn)(const void*, bool);
    WeakGetFn wg = reinterpret_cast<WeakGetFn>(FindExport("?Get@FWeakObjectPtr@@QEBAPEAVUObject@@_N@Z"));
    char* en = wg ? reinterpret_cast<char*>(wg(type + so->GetOffset_ForDebug(), false)) : nullptr; if (!en) return false;
    typedef void (*NameToStrFn)(const void* name, FString* ret);
    NameToStrFn ts = reinterpret_cast<NameToStrFn>(FindExport("?ToString@FName@@QEBA?AVFString@@XZ")); if (!ts) return false;
    int idx = _wtoi(value);
    for (int o = 0x30; o <= 0x80; o += 8) {                                  // UEnum::Names: TArray<FName>
        TArrayBytes* a = reinterpret_cast<TArrayBytes*>(en + o);
        if (!a->Data || a->Num <= 0 || a->Num > 1024 || a->Max < a->Num || IsBadReadPtr(a->Data, a->Num * 12)) continue;
        if (idx >= a->Num) continue;
        FString s{ nullptr, 0, 0 }; ts(a->Data + 12 * idx, &s); if (!s.Data) continue;
        const wchar_t* sn = wcsstr(s.Data, L"::"); wcsncpy_s(out, outN, sn ? sn + 2 : s.Data, _TRUNCATE); FMemory::Free(s.Data); return true;
    }
    return false;
}
static void SetNameProp(UObject* o, const wchar_t* prop, const wchar_t* value) {
    UProperty* p = Prop(o, prop); if (!p) return; FName v(value, FNAME_Add, true); memcpy(reinterpret_cast<char*>(o) + p->GetOffset_ForDebug(), &v, 12);
}
static int ApplyGraphSpec(const wchar_t* specFile, UObject* bp, UObject* gc, UObject* schema) {
    FILE* f = nullptr; if (_wfopen_s(&f, specFile, L"rt, ccs=UTF-8") || !f) { fwprintf(gLog, L"   grafo: no se abre %ls\n", specFile); return -1; }
    static SpecNode nodes[8192]; int nn = 0, errors = 0, links = 0;
    auto find = [&](const wchar_t* id) -> UObject* { for (int i = nn - 1; i >= 0; --i) if (!wcscmp(nodes[i].id, id)) return nodes[i].n; return nullptr; };
    auto add = [&](const wchar_t* id, UObject* n) { if (nn < 8192 && n) { wcsncpy_s(nodes[nn].id, id, _TRUNCATE); nodes[nn++].n = n; } };
    struct GraphRef { wchar_t id[192]; UObject* g; }; static GraphRef graphs[512]; int ng = 0;
    ImportTextFn importText = reinterpret_cast<ImportTextFn>(FindExport("?ImportText@UProperty@@QEBAPEB_WPEB_WPEAXHPEAVUObject@@PEAVFOutputDevice@@@Z"));
    typedef void (*TermFn)(const void* schema, UObject* graph, UClass* cls);
    TermFn term = reinterpret_cast<TermFn>(FindExport("?CreateFunctionGraphTerminators@UEdGraphSchema_K2@@UEBAXAEAVUEdGraph@@PEAVUClass@@@Z"));
    typedef void (*AddNodeFn)(UObject* graph, UObject* node, bool fromUI, bool select);
    AddNodeFn addNode = reinterpret_cast<AddNodeFn>(FindExport("?AddNode@UEdGraph@@QEAAXPEAVUEdGraphNode@@_N1@Z"));
    typedef void (*VoidFn)(UObject* node);
    VoidFn newGuidN = reinterpret_cast<VoidFn>(FindExport("?CreateNewGuid@UEdGraphNode@@QEAAXXZ"));
    typedef bool (*ConnFn)(const void* schema, UObject* a, UObject* b);
    ConnFn conn = reinterpret_cast<ConnFn>(FindExport("?TryCreateConnection@UEdGraphSchema_K2@@UEBA_NPEAVUEdGraphPin@@0@Z"));
    typedef UObject* (*FindFnFn)(const UClass* cls, FName name, int includeSuper);
    FindFnFn findFn = reinterpret_cast<FindFnFn>(FindExport("?FindFunctionByName@UClass@@QEBAPEAVUFunction@@VFName@@W4Type@EIncludeSuperFlag@@@Z"));
    if (gAllocSlot < 0 || gSetFromSlot < 0) {
        const void* alloc = FindExport("?AllocateDefaultPins@UK2Node_CallFunction@@UEAAXXZ"); const void* setFrom = FindExport("?SetFromFunction@UK2Node_CallFunction@@UEAAXPEBVUFunction@@@Z");
        void** vt = *reinterpret_cast<void***>(FindClass(L"K2Node_CallFunction")->GetDefaultObject(true));
        for (int k = 0; k < 400 && (gAllocSlot < 0 || gSetFromSlot < 0); ++k) { if (RealFn(vt[k]) == RealFn(alloc)) gAllocSlot = k; if (RealFn(vt[k]) == RealFn(setFrom)) gSetFromSlot = k; }
    }
    if (!importText || !term || !addNode || !newGuidN || !conn || !findFn || gAllocSlot < 0 || gSetFromSlot < 0) { fclose(f); fwprintf(gLog, L"   grafo: faltan funciones\n"); return -1; }
    TArrayBytes* fg = reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(bp) + 0xE0);
    TArrayBytes* ug = reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(bp) + 0xD0);
    UClass* parentCls = reinterpret_cast<UClass*>(GetObj(bp, L"ParentClass"));
    struct SkelTemp { UObject* g; UObject* n; }; static SkelTemp skelTemp[512]; int nSkelTemp = 0;   // nodos provisionales para el esqueleto
    gAnimGraphBuilt = false;
    static wchar_t line[65536];
    while (fgetws(line, 65536, f)) {
        size_t L = wcslen(line); while (L && (line[L - 1] == L'\n' || line[L - 1] == L'\r')) line[--L] = 0;
        wchar_t* col[8] = {}; int nc = 0; for (wchar_t* c = line; c && nc < 8; ) { col[nc++] = c; wchar_t* t = wcschr(c, L'\t'); if (t) { *t = 0; c = t + 1; } else c = nullptr; }
        if (nc < 2 || !col[0][0] || col[0][0] == L'#') continue;
        wchar_t op = col[0][0]; bool newId = op == L'G' || op == L'N' || op == L'S' || op == L'T' || op == L'Y';
        UObject* n = !newId ? find(col[1]) : nullptr;
        if (!newId && !n) { ++errors; fwprintf(gLog, L"   grafo: nodo desconocido %ls (%lc)\n", col[1], op); continue; }
        if (op == L'Y' && nc >= 7) {
            UObject* owner = find(col[2]); UClass* gcl = FindClass(col[3]); UClass* scl = FindClass(col[4]);
            if (!owner || !gcl || !scl) { ++errors; fwprintf(gLog, L"   grafo: subgrafo %ls sin dueño o clase (%ls, %ls)\n", col[1], col[3], col[4]); continue; }
            UObject* g = StaticConstructObject(gcl, owner, FName(col[5], FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
            SetObj(g, L"Schema", reinterpret_cast<UObject*>(scl)); SetObj(owner, col[6], g);
            UObject* parent = *reinterpret_cast<UObject**>(reinterpret_cast<char*>(owner) + 0x28);   // Outer del dueño = grafo que lo contiene
            if (TArrayPtr* sg = ArrProp(parent, L"SubGraphs")) AppendPtr(sg, g);
            if (ng < 512) { wcsncpy_s(graphs[ng].id, col[1], _TRUNCATE); graphs[ng++].g = g; }
            add(col[1], g); continue;
        }
        if (op == L'G' && nc >= 3) {
            UObject* g = nullptr;
            if (!wcscmp(col[2], L"uber")) g = ug->Num ? reinterpret_cast<UObject**>(ug->Data)[0] : nullptr;
            else if (!wcscmp(col[2], L"anim") && nc >= 4) {
                UClass* acl = FindClass(L"AnimationGraph"); UClass* asc = FindClass(L"AnimationGraphSchema");
                if (acl && asc) {
                    // el blanqueo deja un AnimGraph vacío con su nodo raíz: se reutiliza el grafo y sus nodos pasan al paquete transitorio
                    for (int i = 0; i < fg->Num && !g; ++i) if (ClassOf(reinterpret_cast<UObject**>(fg->Data)[i]) == acl) g = reinterpret_cast<UObject**>(fg->Data)[i];
                    if (g) {
                        typedef UObject* (*TransientFn)();
                        TransientFn tp = reinterpret_cast<TransientFn>(FindExport("?GetTransientPackage@@YAPEAVUPackage@@XZ"));
                        TArrayPtr* old = ArrProp(g, L"Nodes");
                        for (int i = 0; old && tp && i < old->Num; ++i) if (old->Data[i]) old->Data[i]->UObject::Rename(nullptr, tp(), 0x35u);
                        if (old) old->Num = 0;
                    } else {
                        g = StaticConstructObject(acl, bp, FName(col[3], FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
                        AppendPtr(reinterpret_cast<TArrayPtr*>(fg), g);
                    }
                    SetObj(g, L"Schema", reinterpret_cast<UObject*>(asc)); SetBool(g, L"bAllowDeletion", false);
                    add(col[1], g); gAnimGraphBuilt = true;
                }
            }
            else if (!wcscmp(col[2], L"ucs")) g = fg->Num ? reinterpret_cast<UObject**>(fg->Data)[0] : nullptr;
            else if (!wcscmp(col[2], L"func") && nc >= 5) {
                g = StaticConstructObject(FindClass(L"EdGraph"), bp, FName(col[3], FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
                SetObj(g, L"Schema", reinterpret_cast<UObject*>(FindClass(L"EdGraphSchema_K2")));
                if (!wcscmp(col[4], L"own")) {                                 // función propia: firma editable (pines de usuario)
                    UObject* oldFn = findFn(reinterpret_cast<UClass*>(gc), FName(col[3], FNAME_Add, true), 1);
                    UObject* en = StaticConstructObject(FindClass(L"K2Node_FunctionEntry"), g, FName(L"K2Node_FunctionEntry_DNL", FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
                    newGuidN(en); SetNameProp(en, L"SignatureName", col[3]); SetNameProp(en, L"CustomGeneratedFunctionName", col[3]);
                    if (oldFn) SetIntProp(en, L"ExtraFlags", (int)(*reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(oldFn) + 0xA8) & 0x500E000Cu));  // pura, const, acceso, autoridad/cosmética
                    reinterpret_cast<VoidFn>((*reinterpret_cast<void***>(en))[gAllocSlot])(en); addNode(g, en, false, false);
                    AddUserPinsFromFunction(en, oldFn, false, schema);
                    bool hasOut = false;
                    for (char* p = oldFn ? *reinterpret_cast<char**>(reinterpret_cast<char*>(oldFn) + 0x70) : nullptr; p; p = *reinterpret_cast<char**>(p + 0x68)) {
                        uint64_t fl = *reinterpret_cast<uint64_t*>(p + 0x48); if ((fl & 0x80) && ((fl & 0x400) || ((fl & 0x100) && !(fl & 0x8000000)))) hasOut = true; }
                    if (hasOut) {
                        UObject* re = StaticConstructObject(FindClass(L"K2Node_FunctionResult"), g, FName(L"K2Node_FunctionResult_DNL", FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
                        newGuidN(re); SetNameProp(re, L"SignatureName", col[3]); SetIntProp(re, L"NodePosX", 600);
                        reinterpret_cast<VoidFn>((*reinterpret_cast<void***>(re))[gAllocSlot])(re); addNode(g, re, false, false);
                        AddUserPinsFromFunction(re, oldFn, true, schema);
                        // el compilador del esqueleto descarta un nodo de resultado aislado (y con él las salidas de la función):
                        // se enlaza a la entrada hasta que la especificación conecte el cuerpo real
                        conn(schema, PinOf(en, L"then"), PinOf(re, L"execute"));
                        // y descarta las salidas de tipo array sin conectar: se les da una variable temporal hasta generar el esqueleto
                        typedef bool (*ConvT)(const void*, const void*, void*);
                        ConvT convT = reinterpret_cast<ConvT>(FindExport("?ConvertPropertyToPinType@UEdGraphSchema_K2@@QEBA_NPEBVUProperty@@AEAUFEdGraphPinType@@@Z"));
                        int ta = 0;
                        for (char* p = *reinterpret_cast<char**>(reinterpret_cast<char*>(oldFn) + 0x70); p && nSkelTemp < 512; p = *reinterpret_cast<char**>(p + 0x68)) {
                            uint64_t fl = *reinterpret_cast<uint64_t*>(p + 0x48);
                            if (!(fl & 0x80) || !(fl & 0x100) || (fl & 0x8000000) || ClassOf(p) != FindClass(L"ArrayProperty")) continue;
                            FString pn = reinterpret_cast<const UObjectBaseUtility*>(p)->GetPathName(nullptr); const wchar_t* sn = pn.Data;
                            for (const wchar_t* c = pn.Data; c && *c; ++c) if (*c == L'.' || *c == L':') sn = c + 1;
                            wchar_t tn[64]; swprintf(tn, 64, L"DNLTempArray_%d", ta++);
                            UObject* tv = StaticConstructObject(FindClass(L"K2Node_TemporaryVariable"), g, FName(tn, FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
                            newGuidN(tv); UProperty* vt = Prop(tv, L"VariableType"); convT(schema, p, reinterpret_cast<char*>(tv) + vt->GetOffset_ForDebug());
                            reinterpret_cast<VoidFn>((*reinterpret_cast<void***>(tv))[gAllocSlot])(tv); addNode(g, tv, false, false);
                            conn(schema, PinOf(tv, L"Variable"), PinOf(re, sn)); skelTemp[nSkelTemp].g = g; skelTemp[nSkelTemp++].n = tv;
                            if (pn.Data) FMemory::Free(pn.Data);
                        }
                    }
                }
                else term(schema, g, !wcscmp(col[4], L"parent") ? parentCls : reinterpret_cast<UClass*>(gc));
                UObject** d = reinterpret_cast<UObject**>(FMemory::Malloc(sizeof(UObject*) * (fg->Num + 1), 0));
                for (int i = 0; i < fg->Num; ++i) d[i] = reinterpret_cast<UObject**>(fg->Data)[i];
                d[fg->Num] = g; fg->Data = reinterpret_cast<char*>(d); fg->Num = fg->Max = fg->Num + 1;
            }
            if (!g) { ++errors; fwprintf(gLog, L"   grafo: no se pudo preparar %ls\n", col[1]); continue; }
            if (ng < 512) { wcsncpy_s(graphs[ng].id, col[1], _TRUNCATE); graphs[ng++].g = g; }
            TArrayPtr* gn = ArrProp(g, L"Nodes"); wchar_t nid[192];
            if (gn && gn->Num > 0) { swprintf(nid, 192, L"%ls.entry", col[1]); add(nid, gn->Data[0]); LogPins(nid, gn->Data[0]); }
            if (gn && gn->Num > 1) { swprintf(nid, 192, L"%ls.result", col[1]); add(nid, gn->Data[1]); LogPins(nid, gn->Data[1]); }
        } else if (op == L'N' && nc >= 6) {
            UObject* g = nullptr; for (int i = 0; i < ng; ++i) if (!wcscmp(graphs[i].id, col[2])) g = graphs[i].g;
            UClass* c = FindClass(col[3]);
            if (!g || !c) { ++errors; fwprintf(gLog, L"   grafo: nodo %ls sin grafo/clase (%ls)\n", col[1], col[3]); continue; }
            wchar_t nm[160]; swprintf(nm, 160, L"%ls_DNL_%ls", col[3], col[1]); for (wchar_t* c2 = nm; *c2; ++c2) if (*c2 == L'.') *c2 = L'_';
            UObject* node = StaticConstructObject(c, g, FName(nm, FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
            SetIntProp(node, L"NodePosX", _wtoi(col[4])); SetIntProp(node, L"NodePosY", _wtoi(col[5]));
            newGuidN(node); add(col[1], node);
        } else if (op == L'P' && nc >= 4) {
            UProperty* p = Prop(n, col[2]);
            if (p && ClassOf(p) == FindClass(L"NameProperty")) { SetNameProp(n, col[2], col[3]); continue; }   // nombres con espacios: sin ImportText
            const wchar_t* r = p ? importText(p, col[3], reinterpret_cast<char*>(n) + p->GetOffset_ForDebug(), 0, n, GWarn) : nullptr;
            if (!r) { ++errors; fwprintf(gLog, L"   grafo: %ls.%ls = %ls no se pudo asignar\n", col[1], col[2], col[3]); }
        } else if (op == L'F' && nc >= 4) {
            UObject* cls = wcscmp(col[2], L"*") ? ObjByPath(col[2]) : nullptr;
            UObject* fn = cls ? findFn(reinterpret_cast<UClass*>(cls), FName(col[3], FNAME_Find, true), 1)
                              : StaticFindObject(FindClass(L"Function"), ANY_PACKAGE, col[3], false);
            if (!fn) { ++errors; fwprintf(gLog, L"   grafo: función %ls.%ls no encontrada\n", col[2], col[3]); continue; }
            reinterpret_cast<void (*)(UObject*, const UObject*)>((*reinterpret_cast<void***>(n))[gSetFromSlot])(n, fn);
        } else if (op == L'A') {
            reinterpret_cast<VoidFn>((*reinterpret_cast<void***>(n))[gAllocSlot])(n);
            UObject* g = *reinterpret_cast<UObject**>(reinterpret_cast<char*>(n) + 0x28);      // Outer = grafo
            addNode(g, n, false, false); LogPins(col[1], n);
        } else if ((op == L'D' || op == L'O') && nc >= 4) {
            UObject* pin = PinOf(n, col[2]);
            if (!pin) { ++errors; fwprintf(gLog, L"   grafo: pin %ls.%ls no existe\n", col[1], col[2]); continue; }
            if (op == L'D') { wchar_t en[256]; const wchar_t* dv = EnumDefaultFromIndex(pin, col[3], en, 256) ? en : col[3];
                UProperty* dp = Prop(pin, L"DefaultValue"); if (dp) SetFStr(reinterpret_cast<char*>(pin) + dp->GetOffset_ForDebug(), dv); }
            else { UObject* o = ObjByPath(col[3]); if (!o) { ++errors; fwprintf(gLog, L"   grafo: objeto %ls no encontrado\n", col[3]); } SetObj(pin, L"DefaultObject", o); }
        } else if (op == L'L' && nc >= 5) {
            UObject* b2 = find(col[3]); UObject* pa = PinOf(n, col[2]); UObject* pb = b2 ? PinOf(b2, col[4]) : nullptr;
            if (!pa || !pb || !conn(schema, pa, pb)) { ++errors; fwprintf(gLog, L"   grafo: conexión %ls.%ls -> %ls.%ls fallida (%p %p)\n", col[1], col[2], col[3], col[4], (void*)pa, (void*)pb); }
            else ++links;
        } else if (op == L'E' && nc >= 5) {                              // E <id> <pin> <id2> <pin2>: enlace directo
            typedef void (*MakeLinkFn)(UObject* a, UObject* b);
            static MakeLinkFn mk = reinterpret_cast<MakeLinkFn>(FindExport("?MakeLinkTo@UEdGraphPin@@QEAAXPEAV1@@Z"));
            UObject* b2 = find(col[3]); UObject* pa = PinOrDir(n, col[2]); UObject* pb = b2 ? PinOrDir(b2, col[4]) : nullptr;
            if (!mk || !pa || !pb) { ++errors; fwprintf(gLog, L"   grafo: enlace %ls.%ls -> %ls.%ls fallido (%p %p)\n", col[1], col[2], col[3], col[4], (void*)pa, (void*)pb); if (b2) LogPins(col[3], b2); }
            else { mk(pa, pb); ++links; }
        } else if (op == L'Q' && nc >= 4) {                              // Q <id> <propiedad> <id2>
            UObject* t = find(col[3]); if (!t || !Prop(n, col[2])) { ++errors; fwprintf(gLog, L"   grafo: referencia %ls.%ls -> %ls no se pudo asignar\n", col[1], col[2], col[3]); continue; }
            SetObj(n, col[2], t);
        } else if (op == L'U' && nc >= 3 && wcslen(col[2]) == 32) {      // U <id> <GUID>
            UProperty* gp = Prop(n, L"NodeGuid"); if (!gp) { ++errors; continue; }
            uint32_t* v = reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(n) + gp->GetOffset_ForDebug());
            for (int i = 0; i < 4; ++i) { wchar_t h[9]; wcsncpy_s(h, col[2] + 8 * i, 8); v[i] = wcstoul(h, nullptr, 16); }
        } else if (op == L'W' && nc >= 4) {                              // W <transición> <origen> <destino>
            typedef void (*ConnectFn)(UObject* t, UObject* a, UObject* b);
            static ConnectFn cc = reinterpret_cast<ConnectFn>(FindExport("?CreateConnections@UAnimStateTransitionNode@@QEAAXPEAVUAnimStateNodeBase@@0@Z"));
            UObject* a = find(col[2]); UObject* b = find(col[3]);
            if (!cc || !a || !b) { ++errors; fwprintf(gLog, L"   grafo: transición %ls sin estados\n", col[1]); continue; }
            cc(n, a, b); links += 2;
        } else if (op == L'C' && nc >= 3) {                              // C <id> <función>: parámetros y banderas de red de un evento propio
            UObject* oldFn = findFn(reinterpret_cast<UClass*>(gc), FName(col[2], FNAME_Add, true), 1);
            if (!oldFn) { ++errors; fwprintf(gLog, L"   grafo: evento %ls sin función\n", col[2]); continue; }
            AddUserPinsFromFunction(n, oldFn, false, schema);
            UProperty* ff = Prop(n, L"FunctionFlags");                     // FUNC_Net|NetReliable|NetMulticast|NetServer|NetClient
            if (ff) *reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(n) + ff->GetOffset_ForDebug()) = *reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(oldFn) + 0xA8) & 0x012040C0u;
        } else if (op == L'R' && nc >= 3) {                              // R <id> <función>: nodo de resultado adicional de una función propia
            AddUserPinsFromFunction(n, findFn(reinterpret_cast<UClass*>(gc), FName(col[2], FNAME_Add, true), 1), true, schema);
        } else if (op == L'V' && nc >= 4) {                              // V <entrada> <función> <local>: variable local de la función
            UObject* oldFn = findFn(reinterpret_cast<UClass*>(gc), FName(col[2], FNAME_Add, true), 1);
            UProperty* lp = oldFn ? reinterpret_cast<UStruct*>(oldFn)->FindPropertyByName(FName(col[3], FNAME_Add, true)) : nullptr;
            UProperty* arrP = Prop(n, L"LocalVariables");
            if (!lp || !arrP) { ++errors; fwprintf(gLog, L"   grafo: variable local %ls.%ls no encontrada\n", col[2], col[3]); continue; }
            typedef bool (*ConvFn2)(const void*, const UProperty*, void*); typedef void* (*GuidFn2)(void*);
            ConvFn2 conv2 = reinterpret_cast<ConvFn2>(FindExport("?ConvertPropertyToPinType@UEdGraphSchema_K2@@QEBA_NPEBVUProperty@@AEAUFEdGraphPinType@@@Z"));
            GuidFn2 guid2 = reinterpret_cast<GuidFn2>(FindExport("?NewGuid@FGuid@@SA?AV1@XZ"));
            TArrayBytes* lv = reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(n) + arrP->GetOffset_ForDebug());
            char* arr = reinterpret_cast<char*>(FMemory::Malloc(0xD0 * (lv->Num + 1), 0)); if (lv->Num) memcpy(arr, lv->Data, 0xD0 * lv->Num);
            char* e = arr + 0xD0 * lv->Num; memset(e, 0, 0xD0);
            memcpy(e, reinterpret_cast<char*>(lp) + 0x18, 12); guid2(e + 0xC); conv2(schema, lp, e + 0x20); SetFStr(e + 0x78, col[3]);
            FName cat(L"Default", FNAME_Add, true); memcpy(e + 0x88, &cat, 12); *reinterpret_cast<uint64_t*>(e + 0x98) = 0x4;   // CPF_BlueprintVisible
            lv->Data = arr; lv->Num = lv->Max = lv->Num + 1;
        } else if (op == L'M' && nc >= 5) {                              // M <id> <entrada> <función> <local>: referencia a una variable local
            UObject* en = find(col[2]); UProperty* arrP = en ? Prop(en, L"LocalVariables") : nullptr; UProperty* vr = Prop(n, L"VariableReference");
            TArrayBytes* lv = arrP ? reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(en) + arrP->GetOffset_ForDebug()) : nullptr;
            FName want(col[4], FNAME_Add, true); char* found = nullptr;
            for (int i = 0; lv && i < lv->Num; ++i) if (!memcmp(lv->Data + 0xD0 * i, &want, 12)) found = lv->Data + 0xD0 * i;
            if (!found || !vr) { ++errors; fwprintf(gLog, L"   grafo: local %ls de %ls sin declarar\n", col[4], col[3]); continue; }
            char* ref = reinterpret_cast<char*>(n) + vr->GetOffset_ForDebug();                 // FMemberReference
            SetFStr(ref + 0x8, col[3]); memcpy(ref + 0x18, found, 12); memcpy(ref + 0x24, found + 0xC, 16); ref[0x34] = 1;
        } else if (op == L'T' && nc >= 3) {                              // T <propiedad> <texto>: ImportText en el propio Blueprint
            UProperty* p = Prop(bp, col[1]);
            const wchar_t* r = p ? importText(p, col[2], reinterpret_cast<char*>(bp) + p->GetOffset_ForDebug(), 0, bp, GWarn) : nullptr;
            TArrayBytes* arr = p ? reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(bp) + p->GetOffset_ForDebug()) : nullptr;
            if (!r) { ++errors; fwprintf(gLog, L"   grafo: %ls no se pudo asignar\n", col[1]); }
            else fwprintf(gLog, L"   grafo: %ls: %d elementos\n", col[1], arr->Num);
        } else if (op == L'S') {                                         // S -: clase esqueleto (firmas de las funciones propias)
            typedef void (*SkelFn)(UObject* bp, bool force);
            SkelFn skel = reinterpret_cast<SkelFn>(FindExport("?GenerateBlueprintSkeleton@FKismetEditorUtilities@@SAXPEAVUBlueprint@@_N@Z"));
            if (skel) { SetBool(bp, L"bLegacyGeneratedClassIsAuthoritative", false); skel(bp, true); fwprintf(gLog, L"   grafo: esqueleto generado (%p)\n", (void*)GetObj(bp, L"SkeletonGeneratedClass")); }
            typedef bool (*RemoveNodeFn)(UObject* graph, UObject* node);
            RemoveNodeFn rem = reinterpret_cast<RemoveNodeFn>(FindExport("?RemoveNode@UEdGraph@@QEAA_NPEAVUEdGraphNode@@@Z"));
            VoidFn brk = reinterpret_cast<VoidFn>(FindExport("?BreakAllNodeLinks@UEdGraphNode@@QEAAXXZ"));
            for (int i = 0; i < nSkelTemp; ++i) { if (brk) brk(skelTemp[i].n); if (rem) rem(skelTemp[i].g, skelTemp[i].n); }
            nSkelTemp = 0;
            if (!skel) { ++errors; fwprintf(gLog, L"   grafo: sin GenerateBlueprintSkeleton\n"); }
        } else if (op == L'B' && nc >= 5) {                              // B <id> <propiedad componente> <clase componente> <delegado>
            typedef void (*InitBoundFn)(UObject* node, const UProperty* comp, const UProperty* deleg);
            InitBoundFn initB = reinterpret_cast<InitBoundFn>(FindExport("?InitializeComponentBoundEventParams@UK2Node_ComponentBoundEvent@@QEAAXPEBVUObjectProperty@@PEBVUMulticastDelegateProperty@@@Z"));
            UProperty* cp = reinterpret_cast<UStruct*>(gc)->FindPropertyByName(FName(col[2], FNAME_Find, true));
            UObject* cc = ObjByPath(col[3]);
            UProperty* dp = nullptr; wchar_t cand[512]; wcsncpy_s(cand, col[4], _TRUNCATE);
            for (wchar_t* ctx = nullptr, *tok = wcstok_s(cand, L"|", &ctx); tok && cc && !dp; tok = wcstok_s(nullptr, L"|", &ctx))
                dp = reinterpret_cast<UStruct*>(cc)->FindPropertyByName(FName(tok, FNAME_Find, true));
            if (!initB || !cp || !dp) { ++errors; fwprintf(gLog, L"   grafo: evento enlazado %ls.%ls sin datos (%p %p)\n", col[2], col[4], (void*)cp, (void*)dp); continue; }
            initB(n, cp, dp);
        } else if (op == L'X' && nc >= 3) {                              // X <id> seqpin|arraypin  (tras A)
            const char* sym = !wcscmp(col[2], L"seqpin") ? "?AddPinToExecutionNode@UK2Node_ExecutionSequence@@QEAAXXZ"
                            : !wcscmp(col[2], L"arraypin") ? "?AddInputPin@UK2Node_MakeArray@@QEAAXXZ" : nullptr;
            VoidFn fnp = sym ? reinterpret_cast<VoidFn>(FindExport(sym)) : nullptr;
            if (!fnp) { ++errors; fwprintf(gLog, L"   grafo: operación X %ls desconocida\n", col[2]); continue; }
            fnp(n); if (nc >= 4 && !wcscmp(col[3], L"log")) LogPins(col[1], n);
        } else { ++errors; fwprintf(gLog, L"   grafo: línea no reconocida (%ls)\n", col[0]); }
    }
    fclose(f);
    fwprintf(gLog, L"   grafo: %d nodos, %d conexiones, %d errores\n", nn, links, errors); fflush(gLog);
    return errors;
}

// "funcsig - <ruta de clase> <función>": firma (parámetros con tipo y banderas) para kismet_graph.py -> funcsig.tsv
static void FuncSig(const wchar_t* clsPath, const wchar_t* fname) {
    static FILE* out = nullptr;
    if (!out) _wfopen_s(&out, L"..\\..\\..\\Game\\Saved\\ShardImport\\funcsig.tsv", L"at, ccs=UTF-8");
    typedef UObject* (*FindFnFn)(const UClass* cls, FName name, int includeSuper);
    FindFnFn findFn = reinterpret_cast<FindFnFn>(FindExport("?FindFunctionByName@UClass@@QEBAPEAVUFunction@@VFName@@W4Type@EIncludeSuperFlag@@@Z"));
    UObject* cls = wcscmp(clsPath, L"*") ? ObjByPath(clsPath) : nullptr;
    UObject* fn = (cls && findFn) ? findFn(reinterpret_cast<UClass*>(cls), FName(fname, FNAME_Find, true), 1)
                                  : (!cls ? StaticFindObject(FindClass(L"Function"), ANY_PACKAGE, fname, false) : nullptr);
    if (!out) return;
    if (!fn) { fwprintf(out, L"MISSING\t%ls\t%ls\n", clsPath, fname); fflush(out); return; }
    FString owner = reinterpret_cast<const UObjectBaseUtility*>(fn)->GetPathName(nullptr);
    fwprintf(out, L"FUNC\t%ls\t%ls\t%08X\t%ls\n", clsPath, fname, *reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(fn) + 0xA8), owner.Data ? owner.Data : L"");
    for (char* p = *reinterpret_cast<char**>(reinterpret_cast<char*>(fn) + 0x70); p; p = *reinterpret_cast<char**>(p + 0x68)) {
        uint64_t fl = *reinterpret_cast<uint64_t*>(p + 0x48);   // UProperty: ArrayDim +0x40, ElementSize +0x44, PropertyFlags +0x48
        if (!(fl & 0x80)) continue;            // CPF_Parm
        FString pn = reinterpret_cast<const UObjectBaseUtility*>(p)->GetPathName(nullptr);
        FString pc = reinterpret_cast<const UObjectBaseUtility*>(ClassOf(p))->GetPathName(nullptr);
        const wchar_t* sn = pn.Data ? pn.Data : L"?"; for (const wchar_t* c = pn.Data; c && *c; ++c) if (*c == L'.' || *c == L':') sn = c + 1;
        fwprintf(out, L"PARM\t%ls\t%ls\t%016llX\n", sn, pc.Data ? pc.Data : L"?", fl);
    }
    fflush(out);
}

static bool remRootEarly(UObject* o) {
    typedef void (*RootFn)(const void* o);
    RootFn rr = reinterpret_cast<RootFn>(FindExport("?RemoveFromRoot@UObjectBaseUtility@@QEAAXXZ")); if (rr && o) rr(o); return true;
}
static void BpPrep(const wchar_t* pkgPath, const wchar_t* asset, wchar_t* vars, bool parentUcs, const wchar_t* spec = nullptr) {
    wchar_t file[1024]; PackageFile(file, 1024, pkgPath, false);
    UPackage* pkg = LoadPackage(nullptr, pkgPath, 0);
    UObject* bp = pkg ? StaticFindObject(FindClass(L"Object"), reinterpret_cast<UObject*>(pkg), asset, false) : nullptr;
    UObject* gc = bp ? GetObj(bp, L"GeneratedClass") : nullptr;
    if (!bp || !gc) { ++gFail; fwprintf(gLog, L"FALLO bpprep %ls: no carga\n", pkgPath); fflush(gLog); return; }
    // ya convertido (tiene grafos): se salta, así una pasada reanudada no repite el trabajo
    // (un Blueprint de animación blanqueado trae un AnimGraph vacío en FunctionGraphs: lo que indica la conversión es el EventGraph)
    bool isAnimBp = ClassOf(bp) == FindClass(L"AnimBlueprint");
    if (reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(bp) + 0xD0)->Num > 0 || (!isAnimBp && reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(bp) + 0xE0)->Num > 0)) { ++gSkip; return; }
    HMODULE bg = GetModuleHandleW(L"UE4Editor-BlueprintGraph.dll"), ue = GetModuleHandleW(L"UE4Editor-UnrealEd.dll");
    typedef bool (*ConvFn)(const void* schema, const UProperty* p, void* pinType);
    typedef void (*TermFn)(const void* schema, UObject* graph, UClass* cls);
    typedef void (*AddUberFn)(UObject* bp, UObject* graph);
    typedef void (*CompileFn)(UObject* bp, bool regen, bool skipGC, bool saveIntermediate, void* log);
    typedef void* (*GuidFn)(void* ret);
    (void)bg; (void)ue;
    ConvFn conv = reinterpret_cast<ConvFn>(FindExport("?ConvertPropertyToPinType@UEdGraphSchema_K2@@QEBA_NPEBVUProperty@@AEAUFEdGraphPinType@@@Z"));
    TermFn term = reinterpret_cast<TermFn>(FindExport("?CreateFunctionGraphTerminators@UEdGraphSchema_K2@@UEBAXAEAVUEdGraph@@PEAVUClass@@@Z"));
    AddUberFn addUber = reinterpret_cast<AddUberFn>(FindExport("?AddUbergraphPage@FBlueprintEditorUtils@@SAXPEAVUBlueprint@@PEAVUEdGraph@@@Z"));
    CompileFn compile = reinterpret_cast<CompileFn>(FindExport("?CompileBlueprint@FKismetEditorUtilities@@SAXPEAVUBlueprint@@_N11PEAVFCompilerResultsLog@@@Z"));
    GuidFn newGuid = reinterpret_cast<GuidFn>(FindExport("?NewGuid@FGuid@@SA?AV1@XZ"));
    UClass* schemaC = FindClass(L"EdGraphSchema_K2"); UObject* schema = schemaC ? schemaC->GetDefaultObject(true) : nullptr;
    if (!conv || !term || !addUber || !compile || !newGuid || !schema) {
        ++gFail; fwprintf(gLog, L"FALLO bpprep: faltan funciones (conv %p term %p addUber %p compile %p guid %p schema %p)\n", (void*)conv, (void*)term, (void*)addUber, (void*)compile, (void*)newGuid, (void*)schema); fflush(gLog); return; }
    // 1) NewVariables
    TArrayBytes* nv = reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(bp) + 0x158);
    wchar_t* names[512]; int nn = 0;
    for (wchar_t* c = vars; c && *c && nn < 512; ) { wchar_t* bar = wcschr(c, L'|'); if (bar) *bar = 0; names[nn++] = c; c = bar ? bar + 1 : nullptr; }
    int added = 0;
    if (nv->Num == 0 && nn > 0) {
        char* arr = reinterpret_cast<char*>(FMemory::Malloc(0xD0 * nn, 0)); memset(arr, 0, 0xD0 * nn);
        for (int i = 0; i < nn; ++i) {
            UProperty* p = reinterpret_cast<UStruct*>(gc)->FindPropertyByName(FName(names[i], FNAME_Find, true));
            if (!p) { fwprintf(gLog, L"   bpprep %ls: variable %ls no encontrada\n", asset, names[i]); continue; }
            char* e = arr + 0xD0 * added;
            memcpy(e + 0x0, reinterpret_cast<char*>(p) + 0x18, 12);                 // VarName = nombre de la propiedad
            newGuid(e + 0xC);
            conv(schema, p, e + 0x20);
            SetFStr(e + 0x78, names[i]);
            FName cat(L"Default", FNAME_Add, true); memcpy(e + 0x88, &cat, 12);
            *reinterpret_cast<uint64_t*>(e + 0x98) = *reinterpret_cast<uint64_t*>(reinterpret_cast<char*>(p) + 0x48);   // PropertyFlags
            if (added == 0) fwprintf(gLog, L"   bpprep: flags de %ls = %llX (+0x38: %llX)\n", names[i], *reinterpret_cast<uint64_t*>(reinterpret_cast<char*>(p) + 0x48), *reinterpret_cast<uint64_t*>(reinterpret_cast<char*>(p) + 0x40));
            ++added;
        }
        nv->Data = arr; nv->Num = nv->Max = added;
    }
    // 2) grafos base
    TArrayBytes* fg = reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(bp) + 0xE0);
    TArrayBytes* ug = reinterpret_cast<TArrayBytes*>(reinterpret_cast<char*>(bp) + 0xD0);
    UClass* graphC = FindClass(L"EdGraph");
    if (fg->Num == 0 && ClassOf(bp) != FindClass(L"AnimBlueprint")) {   // las instancias de animación no tienen script de construcción
        UObject* g = StaticConstructObject(graphC, bp, FName(L"UserConstructionScript", FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
        SetObj(g, L"Schema", reinterpret_cast<UObject*>(schemaC)); SetBool(g, L"bAllowDeletion", false); SetBool(g, L"bAllowRenaming", false);
        term(schema, g, reinterpret_cast<UClass*>(gc));
        UObject** d = reinterpret_cast<UObject**>(FMemory::Malloc(sizeof(UObject*), 0)); d[0] = g;
        fg->Data = reinterpret_cast<char*>(d); fg->Num = fg->Max = 1;
    }
    if (ug->Num == 0) {
        UObject* g = StaticConstructObject(graphC, bp, FName(L"EventGraph", FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
        SetObj(g, L"Schema", reinterpret_cast<UObject*>(schemaC));
        addUber(bp, g);
    }
    // 2b) llamada a la construcción del padre (si el original la hacía): K2Node_CallParentFunction enlazado tras la entrada
    if (parentUcs && fg->Num > 0) {
        UObject* ucsGraph = reinterpret_cast<UObject**>(fg->Data)[0];
        UClass* parentCls = reinterpret_cast<UClass*>(GetObj(bp, L"ParentClass"));
        typedef UObject* (*FindFnFn)(const UClass* cls, FName name, int includeSuper);
        typedef void (*SetFromFnFn)(UObject* node, const UObject* fn);
        typedef void (*VoidFn)(UObject* node);
        typedef UObject* (*FindPinFn)(const UObject* node, const FStringRaw& name);
        typedef bool (*ConnFn)(const void* schema, UObject* a, UObject* b);
        typedef void (*AddNodeFn)(UObject* graph, UObject* node, bool fromUI, bool select);
        FindFnFn findFn = reinterpret_cast<FindFnFn>(FindExport("?FindFunctionByName@UClass@@QEBAPEAVUFunction@@VFName@@W4Type@EIncludeSuperFlag@@@Z"));
        SetFromFnFn setFrom = reinterpret_cast<SetFromFnFn>(FindExport("?SetFromFunction@UK2Node_CallFunction@@UEAAXPEBVUFunction@@@Z"));
        VoidFn alloc = reinterpret_cast<VoidFn>(FindExport("?AllocateDefaultPins@UK2Node_CallFunction@@UEAAXXZ"));
        VoidFn newGuidN = reinterpret_cast<VoidFn>(FindExport("?CreateNewGuid@UEdGraphNode@@QEAAXXZ"));
        FindPinFn findPin = reinterpret_cast<FindPinFn>(FindExport("?FindPin@UEdGraphNode@@QEBAPEAVUEdGraphPin@@AEBVFString@@@Z"));
        ConnFn conn = reinterpret_cast<ConnFn>(FindExport("?TryCreateConnection@UEdGraphSchema_K2@@UEBA_NPEAVUEdGraphPin@@0@Z"));
        AddNodeFn addNode = reinterpret_cast<AddNodeFn>(FindExport("?AddNode@UEdGraph@@QEAAXPEAVUEdGraphNode@@_N1@Z"));
        UObject* pfn = (findFn && parentCls) ? findFn(parentCls, FName(L"UserConstructionScript", FNAME_Find, true), 1) : nullptr;
        TArrayPtr* nodes = ArrProp(ucsGraph, L"Nodes");
        UObject* entry = (nodes && nodes->Num) ? nodes->Data[0] : nullptr;
        if (pfn && entry && setFrom && alloc && newGuidN && findPin && conn && addNode) {
            UObject* n = StaticConstructObject(FindClass(L"K2Node_CallParentFunction"), ucsGraph, FName(L"K2Node_CallParentFunction_DNL", FNAME_Add, true), (EObjectFlags)0x8, nullptr, false, nullptr);
            SetIntProp(n, L"NodePosX", 300); SetIntProp(n, L"NodePosY", 0);
            newGuidN(n);
            // SetFromFunction y AllocateDefaultPins son virtuales: se llama a la entrada de la tabla del propio nodo
            void** vtN = *reinterpret_cast<void***>(n); int sSet = -1, sAlloc = -1;
            UObject* cf = FindClass(L"K2Node_CallFunction")->GetDefaultObject(true); void** vtC = *reinterpret_cast<void***>(cf);
            for (int k = 0; k < 400 && (sSet < 0 || sAlloc < 0); ++k) { if (RealFn(vtC[k]) == RealFn(reinterpret_cast<void*>(setFrom))) sSet = k; if (RealFn(vtC[k]) == RealFn(reinterpret_cast<void*>(alloc))) sAlloc = k; }
            if (sSet >= 0 && sAlloc >= 0) {
                reinterpret_cast<SetFromFnFn>(vtN[sSet])(n, pfn);
                reinterpret_cast<VoidFn>(vtN[sAlloc])(n);
                addNode(ucsGraph, n, false, false);
                FStringRaw thenName{ const_cast<wchar_t*>(L"then"), 5, 5 }, execName{ const_cast<wchar_t*>(L"execute"), 8, 8 };
                UObject* a = findPin(entry, thenName); UObject* b = findPin(n, execName);
                bool ok = a && b && conn(schema, a, b);
                fwprintf(gLog, L"   bpprep: llamada a la construcción del padre añadida (conectada: %ls)\n", ok ? L"sí" : L"no");
            } else fwprintf(gLog, L"   bpprep: no se encontraron las entradas virtuales del nodo\n");
        } else fwprintf(gLog, L"   bpprep: no se pudo crear la llamada al padre (función %p entrada %p)\n", (void*)pfn, (void*)entry);
    }
    // 2c) grafos reconstruidos desde el bytecode
    if (spec && *spec) { int e = ApplyGraphSpec(spec, bp, gc, schema); if (e != 0) { ++gFail; fwprintf(gLog, L"FALLO bpprep %ls: especificación de grafo\n", pkgPath); fflush(gLog); return; } }
    // 3) Blueprint normal y compilado, conservando los valores por defecto (CDO viejo -> CDO nuevo)
    SetBool(bp, L"bLegacyGeneratedClassIsAuthoritative", false);
    SetBool(bp, L"bRecompileOnLoad", true);
    typedef void (*RootFn)(const void* o);
    typedef void (*CopyPropsFn)(UObject* oldObj, UObject* newObj, const void* params);   // la estructura de parámetros va por referencia
    RootFn addRoot = reinterpret_cast<RootFn>(FindExport("?AddToRoot@UObjectBaseUtility@@QEAAXXZ"));
    RootFn remRoot = reinterpret_cast<RootFn>(FindExport("?RemoveFromRoot@UObjectBaseUtility@@QEAAXXZ"));
    CopyPropsFn copyProps = reinterpret_cast<CopyPropsFn>(FindExport("?CopyPropertiesForUnrelatedObjects@UEngine@@SAXPEAVUObject@@0UFCopyPropertiesForUnrelatedObjectsParams@1@@Z"));
    // 3a) nodos raíz del SCS colgados de un componente nativo/heredado: la compilación les borra el padre; se guarda y se repone
    struct ScsSave { UObject* node; char name[12]; bool native; };
    static ScsSave scsSave[128]; int nScs = 0;
    UObject* scs = GetObj(bp, L"SimpleConstructionScript");
    TArrayPtr* roots = scs ? ArrProp(scs, L"RootNodes") : nullptr;
    if (roots) for (int i = 0; i < roots->Num && nScs < 128; ++i) {
        UObject* n = roots->Data[i]; UProperty* pn = n ? Prop(n, L"ParentComponentOrVariableName") : nullptr; if (!pn) continue;
        ScsSave& s = scsSave[nScs++]; s.node = n; memcpy(s.name, reinterpret_cast<char*>(n) + pn->GetOffset_ForDebug(), 12); s.native = GetBool(n, L"bIsParentComponentNative");
    }
    UObject* oldCDO = reinterpret_cast<UClass*>(gc)->GetDefaultObject(true);
    UProperty* probe =reinterpret_cast<UStruct*>(gc)->FindPropertyByName(FName(L"VacantSpaceCheckRadius", FNAME_Find, true));
    if (probe) fwprintf(gLog, L"   bpprep: VacantSpaceCheckRadius antes = %g\n", *reinterpret_cast<float*>(reinterpret_cast<char*>(oldCDO) + probe->GetOffset_ForDebug()));
    if (addRoot && oldCDO) addRoot(oldCDO);
    // Los Blueprints cargados sin regenerar (blanqueados o protegidos) no tienen SkeletonGeneratedClass (+0x38); el reinstanciador
    // de la compilación lo lee en los hijos de la clase compilada y falla. Mientras se compila se usa su GeneratedClass (+0x40).
    struct SkelFix { UObject* b; }; static SkelFix skelFix[4096]; int nSkel = 0;
    auto compileCovered = [&]() {
        nSkel = 0;
        typedef void (*GetOfClassFn)(UClass* cls, TArrayPtr& res, bool derived, uint32_t excl);
        GetOfClassFn getOfClass = reinterpret_cast<GetOfClassFn>(FindExport("?GetObjectsOfClass@@YAXPEAVUClass@@AEAV?$TArray@PEAVUObject@@VFDefaultAllocator@@@@_NW4EObjectFlags@@@Z"));
        TArrayPtr all{ nullptr, 0, 0 };
        if (getOfClass) getOfClass(FindClass(L"Blueprint"), all, true, 0);
        for (int i = 0; i < all.Num && nSkel < 4096; ++i) {
            char* o = reinterpret_cast<char*>(all.Data[i]);
            if (o && o != reinterpret_cast<char*>(bp) && !*reinterpret_cast<UObject**>(o + 0x38) && *reinterpret_cast<UObject**>(o + 0x40)) {
                *reinterpret_cast<UObject**>(o + 0x38) = *reinterpret_cast<UObject**>(o + 0x40); skelFix[nSkel++].b = all.Data[i];
            }
        }
        if (all.Data) FMemory::Free(all.Data);
        if (nSkel) fwprintf(gLog, L"   bpprep: %d Blueprints sin esqueleto cubiertos durante la compilación\n", nSkel);
        compile(bp, false, true /*sin recolectar basura: el CDO viejo sigue vivo*/, false, nullptr);
        for (int i = 0; i < nSkel; ++i) { char* o = reinterpret_cast<char*>(skelFix[i].b); if (*reinterpret_cast<UObject**>(o + 0x38) == *reinterpret_cast<UObject**>(o + 0x40)) *reinterpret_cast<UObject**>(o + 0x38) = nullptr; }
    };
    compileCovered();
    { UProperty* sp = Prop(bp, L"Status"); int st = sp ? reinterpret_cast<uint8_t*>(bp)[sp->GetOffset_ForDebug()] : -1;   // EBlueprintStatus: 2 = BS_Error
      if (st == 2) { if (remRootEarly(oldCDO)) {} ++gFail; fwprintf(gLog, L"FALLO bpprep %ls: la compilación terminó con errores (ver LogBlueprint en el log del editor); no se guarda\n", pkgPath); fflush(gLog); return; }
      fwprintf(gLog, L"   bpprep: estado tras compilar = %d\n", st); }
    UObject* ngc = GetObj(bp, L"GeneratedClass"); UObject* newCDO = ngc ? reinterpret_cast<UClass*>(ngc)->GetDefaultObject(true) : nullptr;
    // 3b) subobjetos del CDO viejo que el nuevo no tiene (componentes que crea la clase nativa del juego final y no la del DevKit,
    // p. ej. CollisionComp, CapsuleComponent): se trasladan al CDO nuevo con su nombre, y sus referencias a componentes del CDO
    // viejo (AttachParent...) pasan a los del nuevo con el mismo nombre. Así CopyProperties conserva las referencias a ellos.
    typedef void (*GetWithOuterFn)(const void* outer, TArrayPtr& res, bool nested, uint32_t excl);
    typedef UObject* (*FindFastFn)(UClass* cls, UObject* outer, FName name, bool exact, bool anyPkg, uint32_t excl);
    GetWithOuterFn getWithOuter = reinterpret_cast<GetWithOuterFn>(FindExport("?GetObjectsWithOuter@@YAXPEBVUObjectBase@@AEAV?$TArray@PEAVUObject@@VFDefaultAllocator@@@@_NW4EObjectFlags@@@Z"));
    FindFastFn findFast = reinterpret_cast<FindFastFn>(FindExport("?StaticFindObjectFast@@YAPEAVUObject@@PEAVUClass@@PEAV1@VFName@@_N3W4EObjectFlags@@@Z"));
    if (getWithOuter && findFast && oldCDO && newCDO && newCDO != oldCDO) {
        TArrayPtr subs{ nullptr, 0, 0 }; getWithOuter(oldCDO, subs, false, 0);
        UObject* moved[64]; int nMoved = 0, fixed = 0;
        for (int i = 0; i < subs.Num && nMoved < 64; ++i) {
            UObject* s = subs.Data[i]; FName nm(L"None", FNAME_Find, true); memcpy(&nm, reinterpret_cast<char*>(s) + 0x18, 12);
            if (findFast(nullptr, newCDO, nm, false, false, 0)) continue;
            FString path = reinterpret_cast<const UObjectBaseUtility*>(s)->GetPathName(nullptr); if (!path.Data) continue;
            const wchar_t* shortName = path.Data; for (const wchar_t* c = path.Data; *c; ++c) if (*c == L'.' || *c == L':') shortName = c + 1;
            wchar_t nameBuf[256]; wcsncpy_s(nameBuf, shortName, _TRUNCATE); FMemory::Free(path.Data);
            if (s->UObject::Rename(nameBuf, newCDO, 0x35u)) { moved[nMoved++] = s; fwprintf(gLog, L"   bpprep: subobjeto %ls trasladado al CDO nuevo\n", nameBuf); }
        }
        if (subs.Data) FMemory::Free(subs.Data);
        UClass* objPropC = FindClass(L"ObjectProperty");
        for (int i = 0; i < nMoved; ++i)
            // PropertyLink (+0x70) / PropertyLinkNext (+0x68): todas las propiedades, heredadas incluidas (como FindPropertyByName)
            for (char* f = *reinterpret_cast<char**>(reinterpret_cast<char*>(ClassOf(moved[i])) + 0x70); f; f = *reinterpret_cast<char**>(f + 0x68)) {
                    if (ClassOf(f) != objPropC) continue;
                    UObject** slot = reinterpret_cast<UObject**>(reinterpret_cast<char*>(moved[i]) + reinterpret_cast<UProperty*>(f)->GetOffset_ForDebug());
                    UObject* v = *slot; if (!v || *reinterpret_cast<UObject**>(reinterpret_cast<char*>(v) + 0x28) != oldCDO) continue;
                    FName vn(L"None", FNAME_Find, true); memcpy(&vn, reinterpret_cast<char*>(v) + 0x18, 12);
                    UObject* r = findFast(nullptr, newCDO, vn, false, false, 0); if (r) { *slot = r; ++fixed; }
            }
        if (nMoved) fwprintf(gLog, L"   bpprep: %d subobjetos trasladados, %d referencias internas corregidas\n", nMoved, fixed);
    }
    if (copyProps && oldCDO && newCDO && newCDO != oldCDO) {
        // FCopyPropertiesForUnrelatedObjectsParams: bAggressiveDefaultSubobjectReplacement=0, bDoDelta=1, bReplaceObjectClassReferences=1,
        // bCopyDeprecatedProperties=0, bPreserveRootComponent=1
        static const uint8_t params[16] = { 0, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        copyProps(oldCDO, newCDO, params);
        fwprintf(gLog, L"   bpprep: valores por defecto copiados del CDO anterior\n");
    }
    // Con grafo de animación propio, la copia anterior ha traído también los nodos cocinados (índices de enlace y funciones de
    // entrada del juego). Una segunda compilación vuelve a escribir los nodos desde el grafo y conserva las variables.
    if (gAnimGraphBuilt) {
        compileCovered();
        UProperty* sp = Prop(bp, L"Status"); int st = sp ? reinterpret_cast<uint8_t*>(bp)[sp->GetOffset_ForDebug()] : -1;
        fwprintf(gLog, L"   bpprep: estado tras la segunda compilación = %d\n", st);
        if (st == 2) { remRootEarly(oldCDO); ++gFail; fwprintf(gLog, L"FALLO bpprep %ls: la segunda compilación terminó con errores; no se guarda\n", pkgPath); fflush(gLog); return; }
        ngc = GetObj(bp, L"GeneratedClass"); newCDO = ngc ? reinterpret_cast<UClass*>(ngc)->GetDefaultObject(true) : nullptr;
    }
    UProperty* probe2 = ngc ? reinterpret_cast<UStruct*>(ngc)->FindPropertyByName(FName(L"VacantSpaceCheckRadius", FNAME_Find, true)) : nullptr;
    if (probe2 && newCDO) fwprintf(gLog, L"   bpprep: VacantSpaceCheckRadius después = %g\n", *reinterpret_cast<float*>(reinterpret_cast<char*>(newCDO) + probe2->GetOffset_ForDebug()));
    if (remRoot && oldCDO) remRoot(oldCDO);
    int restored = 0;
    for (int i = 0; i < nScs; ++i) {
        UObject* n = scsSave[i].node; UProperty* pn = Prop(n, L"ParentComponentOrVariableName"); char* at = reinterpret_cast<char*>(n) + pn->GetOffset_ForDebug();
        if (memcmp(at, scsSave[i].name, 12) || GetBool(n, L"bIsParentComponentNative") != scsSave[i].native) {
            memcpy(at, scsSave[i].name, 12); SetBool(n, L"bIsParentComponentNative", scsSave[i].native); ++restored; }
    }
    if (restored) fwprintf(gLog, L"   bpprep: %d nodos del SCS recuperan su componente padre\n", restored);
    reinterpret_cast<const UObjectBaseUtility*>(bp)->MarkPackageDirty();
    FDateTime t = { 0 };
    bool saved = UPackage::SavePackage(pkg, bp, (EObjectFlags)0x2, file, reinterpret_cast<FOutputDevice*>(GWarn), nullptr, false, true, 0u, nullptr, t);
    if (saved) { ++gOk; fwprintf(gLog, L"OK bpprep "); Name(bp); fwprintf(gLog, L" [%d variables]\n", added); }
    else { ++gFail; fwprintf(gLog, L"FALLO bpprep %ls: no se pudo guardar\n", pkgPath); }
    fflush(gLog);
}

static void RunJob(wchar_t* kind, wchar_t* src, wchar_t* pkgPath, wchar_t* asset, wchar_t* skel) {
    if (!wcscmp(kind, L"resave")) { Resave(pkgPath, asset); return; }
    if (!wcscmp(kind, L"bpprep")) { BpPrep(pkgPath, asset, skel ? skel : const_cast<wchar_t*>(L""), src && !wcscmp(src, L"parentucs"),
                                           (src && !wcsncmp(src, L"spec:", 5)) ? src + 5 : nullptr); return; }
    if (!wcscmp(kind, L"funcsig")) { FuncSig(pkgPath, asset); return; }
    if (!wcscmp(kind, L"runfn")) {   // "runfn - </Game/paquete> <Blueprint> <función>": ejecuta una función sin parámetros sobre el objeto por defecto (prueba)
        UPackage* pk = LoadPackage(nullptr, pkgPath, 0);
        UObject* b = pk ? StaticFindObject(FindClass(L"Object"), reinterpret_cast<UObject*>(pk), asset, false) : nullptr;
        UObject* gc = b ? GetObj(b, L"GeneratedClass") : nullptr; UObject* cdo = gc ? reinterpret_cast<UClass*>(gc)->GetDefaultObject(true) : nullptr;
        typedef UObject* (*FindFnFn)(const UClass* cls, FName name, int includeSuper);
        FindFnFn findFn = reinterpret_cast<FindFnFn>(FindExport("?FindFunctionByName@UClass@@QEBAPEAVUFunction@@VFName@@W4Type@EIncludeSuperFlag@@@Z"));
        UObject* fn = (gc && findFn) ? findFn(reinterpret_cast<UClass*>(gc), FName(skel, FNAME_Find, true), 1) : nullptr;
        typedef void (*PEFn)(UObject*, UObject*, void*);
        PEFn pe = reinterpret_cast<PEFn>(FindExport("?ProcessEvent@UObject@@UEAAXPEAVUFunction@@PEAX@Z"));
        if (!cdo || !fn || !pe) { ++gFail; fwprintf(gLog, L"FALLO runfn %ls.%ls\n", asset, skel); fflush(gLog); return; }
        fwprintf(gLog, L"   runfn: ejecutando %ls.%ls\n", asset, skel); fflush(gLog);
        char parms[256] = {}; pe(cdo, fn, parms); ++gOk;
        fwprintf(gLog, L"OK runfn %ls.%ls: terminó sin fallos\n", asset, skel); fflush(gLog); return;
    }
    if (!wcscmp(kind, L"structdump")) {   // "structdump - - <NombreStruct o Clase>": propiedades con offset y clase (diagnóstico)
        UObject* st = StaticFindObject(FindClass(L"ScriptStruct"), ANY_PACKAGE, asset, false);
        if (!st) st = reinterpret_cast<UObject*>(FindClass(asset));
        if (!st) { fwprintf(gLog, L"   structdump: %ls no encontrado\n", asset); return; }
        // campos por nombre (lista en la columna 5, separados por comas) con FindPropertyByName
        typedef int32_t (*SizeFn)(const void*);
        SizeFn gss = reinterpret_cast<SizeFn>(GetProcAddress(GetModuleHandleW(L"UE4Editor-CoreUObject.dll"), "?GetStructureSize@UScriptStruct@@QEBAHXZ"));
        fwprintf(gLog, L"   structdump %ls: tamaño %d\n", asset, gss ? gss(st) : -1);
        wchar_t list[2048]; wcsncpy_s(list, skel ? skel : L"", _TRUNCATE);
        for (wchar_t* ctx = nullptr, *tok = wcstok_s(list, L",", &ctx); tok; tok = wcstok_s(nullptr, L",", &ctx)) {
            UProperty* p = reinterpret_cast<UStruct*>(st)->FindPropertyByName(FName(tok, FNAME_Find, true));
            if (!p) { fwprintf(gLog, L"      %ls: no existe\n", tok); continue; }
            FString cn = reinterpret_cast<const UObjectBaseUtility*>(ClassOf(p))->GetPathName(nullptr);
            fwprintf(gLog, L"      +0x%X  %ls  (%ls)\n", p->GetOffset_ForDebug(), tok, cn.Data ? cn.Data : L"?");
        }
        fflush(gLog); return;
    }
    if (!wcscmp(kind, L"landcol")) {   // "landcol - <ruta del componente de colisión> <nombre> <nº de alturas>"
        if (!gLandCol) gLandCol = reinterpret_cast<LandCol*>(calloc(4096, sizeof(LandCol)));
        if (gLandColN < 4096) { LandCol& c = gLandCol[gLandColN++]; wcsncpy_s(c.path, pkgPath, _TRUNCATE); c.count = skel ? _wtoi(skel) : 0; }
        return;
    }
    if (!wcscmp(kind, L"landtex") || !wcscmp(kind, L"landheight")) {   // datos de terreno para el próximo mapa
        if (!wcscmp(kind, L"landtex")) {
            if (!gLandTex) gLandTex = reinterpret_cast<LandTex*>(calloc(4096, sizeof(LandTex)));
            if (gLandTexN < 4096) { LandTex& t = gLandTex[gLandTexN++]; wcsncpy_s(t.raw, src, _TRUNCATE); wcsncpy_s(t.path, pkgPath, _TRUNCATE);
                                    swscanf_s(skel ? skel : L"0x0x0", L"%dx%dx%d", &t.w, &t.h, &t.mips); }
        } else {
            if (!gLandH) gLandH = reinterpret_cast<LandHeight*>(calloc(4096, sizeof(LandHeight)));
            if (gLandHN < 4096) { LandHeight& h = gLandH[gLandHN++]; wcsncpy_s(h.raw, src, _TRUNCATE); wcsncpy_s(h.path, pkgPath, _TRUNCATE); h.verts = skel ? _wtoi(skel) : 0; }
        }
        return;
    }
    if (!wcscmp(kind, L"preload")) {   // "preload - </Game/paquete> <objeto>": cargar del todo antes del siguiente trabajo
        wchar_t full[1024]; swprintf(full, 1024, L"%ls.%ls", pkgPath, asset); UObject* o = LoadByPath(full);
        if (o && gPreN < 256) gPre[gPreN++] = o;       // se añaden al World del siguiente mapa (ExtraReferencedObjects)
        fwprintf(gLog, L"   precargado %ls: %ls\n", full, o ? L"sí" : L"NO"); fflush(gLog); return;
    }
    if (!wcscmp(kind, L"texprops")) { TexProps(pkgPath, asset, skel ? skel : const_cast<wchar_t*>(L"")); return; }
    if (!wcscmp(kind, L"launder")) { Launder(pkgPath, asset); return; }
    if (!wcscmp(kind, L"meshmat")) { MeshMat(pkgPath, asset, skel ? skel : const_cast<wchar_t*>(L"")); return; }
    wchar_t file[1024]; PackageFile(file, 1024, pkgPath, false);
    if (GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES) { ++gSkip; return; }   // ya importado (reanudable)
    gUsedExistingSkeleton = false;
    StaticImportObjectFn imp = reinterpret_cast<StaticImportObjectFn>(Proc(L"UE4Editor-UnrealEd.dll",
        "?StaticImportObject@UFactory@@SAPEAVUObject@@PEAVUClass@@PEAV2@VFName@@W4EObjectFlags@@PEB_W1PEAV1@4PEAVFFeedbackContext@@H@Z"));
    const bool cube = !wcscmp(kind, L"cube");                 // "cube <dds> <pkg> <asset> <srgb>:<compresión>" (DDS de cubo sin comprimir)
    const wchar_t* fcls = (!wcscmp(kind, L"tex") || cube) ? L"TextureFactory" : !wcscmp(kind, L"sound") ? L"SoundFactory" : L"FbxFactory";
    UClass* factoryClass = FindClass(fcls);
    UObject* factory = factoryClass ? StaticConstructObject(factoryClass, reinterpret_cast<UObject*>(GetTransientPackage()), FName(L"None", FNAME_Add, true), RF_NoFlags, nullptr, false, nullptr) : nullptr;
    if (!imp || !factory) { ++gFail; fwprintf(gLog, L"FALLO %ls %ls: sin fabrica/importador\n", kind, asset); return; }
    UClass* resultClass = nullptr;
    if (!wcscmp(fcls, L"FbxFactory")) {
        UObject* ui = GetObj(factory, L"ImportUI");
        if (!ui) { ++gFail; fwprintf(gLog, L"FALLO %ls: FbxFactory sin ImportUI\n", asset); return; }
        uint8_t type = !wcscmp(kind, L"static") ? 0 : !wcscmp(kind, L"skel") ? 1 : 2;   // EFBXImportType: StaticMesh, SkeletalMesh, Animation
        SetByte(ui, L"MeshTypeToImport", type);
        SetBool(ui, L"bImportMesh", type != 2);
        SetBool(ui, L"bImportAsSkeletal", type != 0);
        SetBool(ui, L"bImportAnimations", type == 2);
        SetBool(ui, L"bImportMaterials", false); SetBool(ui, L"bImportTextures", false);
        SetBool(ui, L"bCreatePhysicsAsset", false);
        SetBool(ui, L"bOverrideFullName", true);
        if (type == 2) {
            UObject* sk = (skel && *skel) ? LoadByPath(skel) : nullptr;
            if (!sk) { ++gFail; fwprintf(gLog, L"FALLO anim %ls: esqueleto no encontrado %ls\n", asset, skel ? skel : L"-"); return; }
            SetObj(ui, L"Skeleton", sk);
        } else if (type == 1 && skel && *skel) {
            // Malla esquelética: si su esqueleto real ya existe (del juego base o importado antes) se importa contra él.
            if (UObject* sk = LoadByPath(skel)) { SetObj(ui, L"Skeleton", sk); gUsedExistingSkeleton = true; }
        }
        SetBool(factory, L"bDetectImportTypeOnImport", false);
        resultClass = FindClass(type == 0 ? L"StaticMesh" : type == 1 ? L"SkeletalMesh" : L"AnimSequence");
    } else resultClass = FindClass(cube ? L"TextureCube" : !wcscmp(kind, L"tex") ? L"Texture2D" : L"SoundWave");
    int cubeSRGB = 1, cubeComp = 0;
    if (cube) {
        if (skel && *skel) swscanf_s(skel, L"%d:%d", &cubeSRGB, &cubeComp);
        SetByte(factory, L"CompressionSettings", (uint8_t)cubeComp);
    }
    // Texturas: tipo por sufijo (como en el juego): _N normal; máscaras/empaquetados sin sRGB; el resto color.
    int texKind = 0;   // 0 color, 1 normal, 2 máscara
    if (!wcscmp(kind, L"tex")) {
        size_t al = wcslen(asset);
        auto ends = [&](const wchar_t* suf) { size_t sl = wcslen(suf); return al >= sl && !_wcsicmp(asset + al - sl, suf); };
        if (ends(L"_N") || ends(L"_Normal") || ends(L"_NM") || ends(L"_NRM")) texKind = 1;
        else if (ends(L"_MSR") || ends(L"_ORM") || ends(L"_M") || ends(L"_R") || ends(L"_S") || ends(L"_AO") || ends(L"_Mask") || ends(L"_MK")
                 || ends(L"_color") || ends(L"_H") || ends(L"_Height") || ends(L"_Alpha") || ends(L"_A") || ends(L"_E") || ends(L"_Emissive")) texKind = 2;
        SetByte(factory, L"CompressionSettings", texKind == 1 ? 1 : texKind == 2 ? 2 : 0);   // TC_Default / TC_Normalmap / TC_Masks
    }
    UPackage* pkg = CreatePackage(nullptr, pkgPath);
    UObject* obj = imp(resultClass, reinterpret_cast<UObject*>(pkg), FName(asset, FNAME_Add, true), (EObjectFlags)0x3 /*Public|Standalone*/, src, nullptr, factory, nullptr, GWarn, 0);
    // El importador FBX de animaciones crea la secuencia con el nombre de la toma; se busca la del nombre pedido.
    UObject* found = StaticFindObject(FindClass(L"Object"), reinterpret_cast<UObject*>(pkg), asset, false);
    if (!found) found = obj;
    if (!found) { ++gFail; fwprintf(gLog, L"FALLO %ls %ls <- %ls\n", kind, asset, src); fflush(gLog); return; }
    if (!wcscmp(kind, L"tex")) {
        SetByte(found, L"CompressionSettings", texKind == 1 ? 1 : texKind == 2 ? 2 : 0);
        SetBool(found, L"SRGB", texKind == 0);
        found->PostEditChange();                            // reconstruye la compresión con estos ajustes
    }
    if (cube) {
        if (ClassOf(found) != FindClass(L"TextureCube")) { ++gFail; fwprintf(gLog, L"FALLO cube %ls: el DDS no se importó como TextureCube\n", asset); fflush(gLog); return; }
        SetByte(found, L"CompressionSettings", (uint8_t)cubeComp);
        SetBool(found, L"SRGB", cubeSRGB != 0);
        found->PostEditChange();
    }
    FDateTime t = { 0 };
    // Malla esquelética: el esqueleto tiene que quedar en la ruta real del juego (campo 5, "/Game/.../X_Skeleton.X_Skeleton").
    if (!wcscmp(kind, L"skel")) {
        UObject* skObj = GetObj(found, L"Skeleton");
        if (skObj) {
            FString sp = reinterpret_cast<const UObjectBaseUtility*>(skObj)->GetPathName(nullptr);
            wchar_t cur[512] = { 0 }; if (sp.Data) { wcsncpy_s(cur, sp.Data, _TRUNCATE); FMemory::Free(sp.Data); }
            bool isTheShard = wcsncmp(cur, L"/Game/TheShard/", 15) == 0;
            if (!gUsedExistingSkeleton && skel && *skel && _wcsicmp(cur, skel) != 0) {
                // creado con el nombre por defecto (<Malla>_Skeleton): se mueve a la ruta real antes de guardar nada
                wchar_t realPkg[512]; wcsncpy_s(realPkg, skel, _TRUNCATE); wchar_t* d2 = wcschr(realPkg, L'.'); if (d2) *d2 = 0;
                const wchar_t* realName = wcsrchr(skel, L'.') ? wcsrchr(skel, L'.') + 1 : skel;
                UPackage* np = CreatePackage(nullptr, realPkg);
                bool rn = skObj->UObject::Rename(realName, reinterpret_cast<UObject*>(np), 0x35u);
                fwprintf(gLog, L"   esqueleto movido a la ruta real %ls -> %ls (%d)\n", cur, skel, rn ? 1 : 0);
                wcsncpy_s(cur, skel, _TRUNCATE); isTheShard = wcsncmp(cur, L"/Game/TheShard/", 15) == 0;
            }
            // Solo se guardan esqueletos de TheShard: los del juego base (DevKit 2018) no se modifican.
            if (isTheShard) {
                wchar_t skPath[512]; wcsncpy_s(skPath, cur, _TRUNCATE); wchar_t* dot = wcschr(skPath, L'.'); if (dot) *dot = 0;
                wchar_t skFile[1024]; PackageFile(skFile, 1024, skPath, false); EnsureDirs(skFile);
                UPackage* sPkg = CreatePackage(nullptr, skPath);
                bool s2 = UPackage::SavePackage(sPkg, skObj, (EObjectFlags)0x2, skFile, reinterpret_cast<FOutputDevice*>(GWarn), nullptr, false, true, 0u, nullptr, t);
                fwprintf(gLog, L"   esqueleto "); Name(skObj); fwprintf(gLog, L" guardado=%d\n", s2 ? 1 : 0);
            } else { fwprintf(gLog, L"   esqueleto del juego base (no se guarda): "); Name(skObj); fwprintf(gLog, L"\n"); }
        }
    }
    reinterpret_cast<const UObjectBaseUtility*>(found)->MarkPackageDirty();
    EnsureDirs(file);
    bool saved = UPackage::SavePackage(pkg, found, (EObjectFlags)0x2, file, reinterpret_cast<FOutputDevice*>(GWarn), nullptr, false, true, 0u, nullptr, t);
    // SoundWave genera sus datos comprimidos durante el guardado y escribe un nombre que no estaba en la tabla de nombres
    // (al cargar: "Bad name index -1"). Un segundo guardado, con los datos ya generados, deja el paquete coherente.
    if (!wcscmp(kind, L"sound")) saved = UPackage::SavePackage(pkg, found, (EObjectFlags)0x2, file, reinterpret_cast<FOutputDevice*>(GWarn), nullptr, false, true, 0u, nullptr, t);
    ++gOk; fwprintf(gLog, L"OK %ls ", kind); Name(found); fwprintf(gLog, L" [%ls] guardado=%d\n", L"", saved ? 1 : 0); fflush(gLog);
}

// Una excepción dentro de la devolución de llamada de un temporizador (WM_TIMER) la suprime Windows en silencio: el trabajo se
// cortaba y el editor parecía colgado. Cada trabajo va protegido: se anota la dirección (módulo+RVA) y se pasa al siguiente.
// ¿Apunta p a un UObject? Se comprueba con cuidado (memoria legible, clase legible) y se escribe su ruta.
static void RegName(const wchar_t* reg, void* p) {
    if (!p || reinterpret_cast<uintptr_t>(p) < 0x10000) return;
    MEMORY_BASIC_INFORMATION mi{}; if (!VirtualQuery(p, &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return;
    __try {
        UClass* c = ClassOf(p); if (!c) return;
        MEMORY_BASIC_INFORMATION mc{}; if (!VirtualQuery(c, &mc, sizeof(mc)) || mc.State != MEM_COMMIT) return;
        if (ClassOf(c) != UClass::StaticClass() && ClassOf(ClassOf(c)) != UClass::StaticClass()) return;
        FString s = reinterpret_cast<const UObjectBaseUtility*>(p)->GetPathName(nullptr);
        FString cs = reinterpret_cast<const UObjectBaseUtility*>(c)->GetPathName(nullptr);
        fwprintf(gLog, L"\n      %ls = %ls (%ls)", reg, s.Data ? s.Data : L"?", cs.Data ? cs.Data : L"?");
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// Como RegName, pero solo si el nombre de la clase contiene 'filter'. Devuelve si lo escribió.
static bool RegNameIf(const wchar_t* reg, void* p, const wchar_t* filter) {
    if (!p || reinterpret_cast<uintptr_t>(p) < 0x10000 || (reinterpret_cast<uintptr_t>(p) & 7)) return false;
    MEMORY_BASIC_INFORMATION mi{}; if (!VirtualQuery(p, &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !(mi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY))) return false;
    __try {
        UClass* c = ClassOf(p); if (!c || (reinterpret_cast<uintptr_t>(c) & 7)) return false;
        MEMORY_BASIC_INFORMATION mc{}; if (!VirtualQuery(c, &mc, sizeof(mc)) || mc.State != MEM_COMMIT) return false;
        if (ClassOf(c) != UClass::StaticClass()) return false;
        FString cs = reinterpret_cast<const UObjectBaseUtility*>(c)->GetPathName(nullptr);
        bool match = cs.Data && wcsstr(cs.Data, filter);
        if (match) { FString s = reinterpret_cast<const UObjectBaseUtility*>(p)->GetPathName(nullptr);
                     fwprintf(gLog, L"\n      %ls: %ls (%ls)", reg, s.Data ? s.Data : L"?", cs.Data);
                     UObject* sm = GetObj(reinterpret_cast<UObject*>(p), L"SkeletalMesh");            // malla asignada al componente
                     if (sm) { FString ms = reinterpret_cast<const UObjectBaseUtility*>(sm)->GetPathName(nullptr); FString mc = reinterpret_cast<const UObjectBaseUtility*>(ClassOf(sm))->GetPathName(nullptr);
                               fwprintf(gLog, L"\n         SkeletalMesh = %ls (%ls)", ms.Data ? ms.Data : L"?", mc.Data ? mc.Data : L"?"); }
                     else if (Prop(reinterpret_cast<UObject*>(p), L"SkeletalMesh")) fwprintf(gLog, L"\n         SkeletalMesh = None"); }
        return match;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static int JobFilter(EXCEPTION_POINTERS* ep, const wchar_t* pkgPath) {
    void* addr = ep->ExceptionRecord->ExceptionAddress; HMODULE m = nullptr; wchar_t mod[MAX_PATH] = L"?";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &m)) GetModuleFileNameW(m, mod, MAX_PATH);
    const wchar_t* base = wcsrchr(mod, L'\\'); base = base ? base + 1 : mod;
    fwprintf(gLog, L"FALLO %ls: excepción 0x%08X en %ls+0x%llX", pkgPath, ep->ExceptionRecord->ExceptionCode, base,
             (unsigned long long)((char*)addr - (char*)m));
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) fwprintf(gLog, L" (lectura/escritura en 0x%llX)", (unsigned long long)ep->ExceptionRecord->ExceptionInformation[1]);
    if (ep->ExceptionRecord->ExceptionCode == 1) {   // aserción/fallo del motor: el mensaje queda en GErrorHist
        const wchar_t* hist = reinterpret_cast<const wchar_t*>(GetProcAddress(GetModuleHandleW(L"UE4Editor-Core.dll"), "?GErrorHist@@3PA_WA"));
        if (hist) { wchar_t msg[1200]; wcsncpy_s(msg, hist, _TRUNCATE); fwprintf(gLog, L"\n      mensaje: %ls", msg); }
    }
    // registros que apuntan a objetos del motor: nombre completo (p. ej. el componente o la malla implicados)
    { CONTEXT* c = ep->ContextRecord; DWORD64 regs[] = { c->Rcx, c->Rdx, c->Rbx, c->Rsi, c->Rdi, c->R12, c->R13, c->R14, c->R15 };
      const wchar_t* rn[] = { L"rcx", L"rdx", L"rbx", L"rsi", L"rdi", L"r12", L"r13", L"r14", L"r15" };
      for (int i = 0; i < 9; ++i) RegName(rn[i], reinterpret_cast<void*>(regs[i])); }
    // objetos de tipo malla o componente cuyos punteros están en la pila (identifican el componente/malla del fallo)
    { void** s = reinterpret_cast<void**>(ep->ContextRecord->Rsp); void* seen[24] = { 0 }; int ns = 0;
      for (int k = 0; k < 2048 && ns < 24; ++k) {
          void* a = nullptr; __try { a = s[k]; } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
          bool dup = false; for (int j = 0; j < ns; ++j) dup |= seen[j] == a; if (dup || !a) continue;
          if (RegNameIf(L"pila", a, L"Mesh")) seen[ns++] = a;
      } }
    // direcciones de retorno candidatas en la pila (para localizar la función que llamó)
    void** sp = reinterpret_cast<void**>(ep->ContextRecord->Rsp); int shown = 0;
    for (int k = 0; k < 512 && shown < 30; ++k) {
        HMODULE mm = nullptr; void* a = nullptr; __try { a = sp[k]; } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
        if (a && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)a, &mm) && mm) {
            wchar_t mn[MAX_PATH]; GetModuleFileNameW(mm, mn, MAX_PATH); const wchar_t* b2 = wcsrchr(mn, L'\\');
            fwprintf(gLog, L"\n      pila: %ls+0x%llX", b2 ? b2 + 1 : mn, (unsigned long long)((char*)a - (char*)mm)); ++shown;
        }
    }
    fwprintf(gLog, L"\n"); fflush(gLog);
    return EXCEPTION_EXECUTE_HANDLER;
}
static void RunJobSafe(wchar_t* kind, wchar_t* src, wchar_t* pkgPath, wchar_t* asset, wchar_t* skel) {
    __try { RunJob(kind, src, pkgPath, asset, skel); }
    __except (JobFilter(GetExceptionInformation(), pkgPath)) {
        // Tras un fallo a mitad de carga el editor queda en mal estado (los trabajos siguientes fallan en cadena): se cierra ya.
        // current.txt sigue apuntando a este paquete, así que la pasada siguiente lo salta (crashed.txt) y sigue con el resto.
        ++gFail; fwprintf(gLog, L"   (se cierra el editor para seguir con un proceso limpio)\n"); fflush(gLog);
        TerminateProcess(GetCurrentProcess(), 3);
    }
}

static void RunAll(const wchar_t* jobs) {
    bool* autoTest = reinterpret_cast<bool*>(Proc(L"UE4Editor-Core.dll", "?GIsAutomationTesting@@3_NA"));
    if (autoTest) *autoTest = true;                                       // sin diálogos de opciones
    // DNLSHARD_USERTEST=1: ningún parche en memoria (se comporta como el editor del usuario, solo con el plugin protector)
    const bool userTest = GetEnvironmentVariableW(L"DNLSHARD_USERTEST", nullptr, 0) > 0;
    if (userTest) { SetEnvironmentVariableW(L"DNLSHARD_ALLOW_REGEN", L"1"); fwprintf(gLog, L"   MODO PRUEBA DE USUARIO: sin parches\n"); }
    else PatchSoundCuePostLoad();
    fwprintf(gLog, L"   parche USoundCue::PostLoad: %ls\n", gCuePatched ? L"aplicado" : L"NO");
    if (GetEnvironmentVariableW(L"DNLSHARD_ALLOW_REGEN", nullptr, 0) == 0) { PatchNoBlueprintRegeneration(); PatchNoRecompileAll(); PatchNoRegenerateInline(); }   // =1: comportamiento normal (pruebas)
    fwprintf(gLog, L"   sin recompilación al cargar: %d tablas; sin regeneración en línea: %ls\n", gNoRecompileSlots, gNoRegenInline ? L"sí" : L"no");
    fwprintf(gLog, L"   parche sin regeneración de Blueprints: %ls\n", gNoRegen ? L"aplicado" : L"NO");
    if (!userTest) PatchLandscapeCook();
    fwprintf(gLog, L"   parche cocinado de colisión de terreno: %ls\n", gLandCookPatched ? L"aplicado" : L"NO");
    typedef void (*SuppressFn)();
    if (SuppressFn s = reinterpret_cast<SuppressFn>(Proc(L"UE4Editor-UnrealEd.dll", "?SuppressImportOverwriteDialog@UTextureFactory@@SAXXZ"))) s();
    if (SuppressFn s = reinterpret_cast<SuppressFn>(Proc(L"UE4Editor-UnrealEd.dll", "?SuppressImportResolutionWarningDialog@UTextureFactory@@SAXXZ"))) s();
    if (SuppressFn s = reinterpret_cast<SuppressFn>(Proc(L"UE4Editor-UnrealEd.dll", "?SuppressImportOverwriteDialog@USoundFactory@@SAXXZ"))) s();
    FILE* f = nullptr; _wfopen_s(&f, jobs, L"r, ccs=UTF-8");
    if (!f) { fwprintf(gLog, L"No se puede abrir %ls\n", jobs); return; }
    // Protección contra cierres del editor: antes de cada trabajo se escribe su paquete en current.txt. Si el editor se cae,
    // en la pasada siguiente ese paquete pasa a crashed.txt y se salta (se cuenta como fallido) en esta y en las siguientes.
    const wchar_t* curFile = L"..\\..\\..\\Game\\Saved\\ShardImport\\current.txt";
    const wchar_t* crashFile = L"..\\..\\..\\Game\\Saved\\ShardImport\\crashed.txt";
    static wchar_t crashed[512][512]; int nCrashed = 0;
    { FILE* c = nullptr; _wfopen_s(&c, curFile, L"r, ccs=UTF-8");
      if (c) { wchar_t l[512] = { 0 }; if (fgetws(l, 512, c)) { size_t k = wcslen(l); while (k && (l[k - 1] == L'\n' || l[k - 1] == L'\r')) l[--k] = 0;
                 if (k) { FILE* w = nullptr; _wfopen_s(&w, crashFile, L"a, ccs=UTF-8"); if (w) { fwprintf(w, L"%ls\n", l); fclose(w); } } }
               fclose(c); DeleteFileW(curFile); } }
    { FILE* c = nullptr; _wfopen_s(&c, crashFile, L"r, ccs=UTF-8");
      if (c) { while (nCrashed < 512 && fgetws(crashed[nCrashed], 512, c)) { size_t k = wcslen(crashed[nCrashed]); while (k && (crashed[nCrashed][k - 1] == L'\n' || crashed[nCrashed][k - 1] == L'\r')) crashed[nCrashed][--k] = 0; if (k) ++nCrashed; } fclose(c); } }
    static wchar_t line[65536];
    while (fgetws(line, 65536, f)) {
        size_t n = wcslen(line); while (n && (line[n - 1] == L'\n' || line[n - 1] == L'\r')) line[--n] = 0;
        if (!n || line[0] == L'#') continue;
        wchar_t* fld[6] = { 0 }; int nf = 0; wchar_t* p = line;
        while (p && nf < 6) { wchar_t* t = wcschr(p, L'\t'); if (t) *t = 0; fld[nf++] = p; p = t ? t + 1 : nullptr; }
        if (nf < 4) continue;
        bool skip = false;
        for (int k = 0; k < nCrashed && !skip; ++k) if (!_wcsicmp(crashed[k], fld[2])) skip = true;
        if (skip) { ++gFail; fwprintf(gLog, L"FALLO %ls %ls: cerró el editor en una pasada anterior (se salta)\n", fld[0], fld[2]); fflush(gLog); continue; }
        { FILE* c = nullptr; _wfopen_s(&c, curFile, L"w, ccs=UTF-8"); if (c) { fwprintf(c, L"%ls\n", fld[2]); fclose(c); } }
        // GIsAutomationTesting solo para las importaciones (evita sus diálogos). Con él activo, un error registrado mientras se
        // carga un paquete hace que FAutomationTestFramework::InternalStopTest lea un test nulo y el editor se cae.
        const bool isImport = !wcscmp(fld[0], L"skel") || !wcscmp(fld[0], L"anim") || !wcscmp(fld[0], L"static") ||
                              !wcscmp(fld[0], L"tex") || !wcscmp(fld[0], L"sound") || !wcscmp(fld[0], L"cube");
        if (autoTest) *autoTest = isImport;
        RunJobSafe(fld[0], fld[1], fld[2], fld[3], nf > 4 ? fld[4] : nullptr);
    }
    DeleteFileW(curFile);
    fclose(f);
    if (autoTest) *autoTest = false;
    fwprintf(gLog, L"RESUMEN: importados %d, ya existian %d, fallidos %d\n", gOk, gSkip, gFail);
}

static UINT_PTR gTimer = 0; static int gTicks = 0;
static void CALLBACK TimerProc(HWND, UINT, UINT_PTR, DWORD) {
    if (++gTicks < 5) return;                                             // unos segundos tras el arranque
    KillTimer(nullptr, gTimer); gTimer = 0;
    wchar_t jobs[1024] = { 0 }; GetEnvironmentVariableW(L"DNLSHARD_JOBS", jobs, 1024);
    CreateDirectoryW(L"..\\..\\..\\Game\\Saved\\ShardImport", nullptr);
    _wfopen_s(&gLog, L"..\\..\\..\\Game\\Saved\\ShardImport\\report.txt", L"a, ccs=UTF-8");
    if (gLog) { fwprintf(gLog, L"\n=== DNLShardImport: %ls ===\n", jobs); RunAll(jobs); fwprintf(gLog, L"=== fin ===\n"); fclose(gLog); gLog = nullptr; }
    FWindowsPlatformMisc::RequestExit(false);
}

// Modo comando (UE4Editor-Cmd ... -run=X): sin Slate ni AutomationWorker, que es lo que hace caer o bloquear el editor gráfico
// cuando una carga dispara tareas lentas (p. ej. compresión de audio de los SoundCue). Los trabajos se ejecutan al arrancar el
// módulo (fase PostEngineInit) y después sigue el commandlet pedido.
static bool IsCommandletRun() {
    const wchar_t* cl = GetCommandLineW(); wchar_t low[4096]; wcsncpy_s(low, cl, _TRUNCATE); _wcslwr_s(low);
    return wcsstr(low, L"-run=") != nullptr;
}
static void RunFromEnv() {
    wchar_t jobs[1024] = { 0 }; GetEnvironmentVariableW(L"DNLSHARD_JOBS", jobs, 1024);
    CreateDirectoryW(L"..\\..\\..\\Game\\Saved\\ShardImport", nullptr);
    _wfopen_s(&gLog, L"..\\..\\..\\Game\\Saved\\ShardImport\\report.txt", L"a, ccs=UTF-8");
    if (gLog) { fwprintf(gLog, L"\n=== DNLShardImport: %ls ===\n", jobs); RunAll(jobs); fwprintf(gLog, L"=== fin ===\n"); fclose(gLog); gLog = nullptr; }
}
// En 4.5 los commandlets se ejecutan dentro de PreInit, antes de la fase PostEngineInit; por eso el módulo se carga en la fase
// Default y sustituye en la tabla virtual de ULoadPackageCommandlet su Main (no exportado) por HookMain, que ejecuta los trabajos
// con el motor ya iniciado. Main se localiza comparando las tablas de UCommandlet y ULoadPackageCommandlet: solo difieren el
// destructor (al principio) y Main, que es la última entrada distinta.
static int32_t HookMain(void* self, const void* params) { RunFromEnv(); return 0; }
// Sigue los saltos de enlace incremental (E9 rel32) y de importación (FF 25 [rip+x]) hasta la función real.
static const void* RealFn(const void* p) {
    for (int i = 0; i < 8 && p; ++i) {
        const uint8_t* c = reinterpret_cast<const uint8_t*>(p);
        if (c[0] == 0xE9) p = c + 5 + *reinterpret_cast<const int32_t*>(c + 1);
        else if (c[0] == 0xFF && c[1] == 0x25) p = *reinterpret_cast<const void* const*>(c + 6 + *reinterpret_cast<const int32_t*>(c + 2));
        else break;
    }
    return p;
}
static void InstallCommandletHook() {
    FILE* dbg = nullptr; CreateDirectoryW(L"..\\..\\..\\Game\\Saved\\ShardImport", nullptr);
    _wfopen_s(&dbg, L"..\\..\\..\\Game\\Saved\\ShardImport\\hook.txt", L"w, ccs=UTF-8");
    UClass* base = FindClass(L"Commandlet"); UClass* lp = FindClass(L"LoadPackageCommandlet");
    UObject* cb = base ? base->GetDefaultObject(true) : nullptr; UObject* cl = lp ? lp->GetDefaultObject(true) : nullptr;
    if (!cb || !cl) { if (dbg) { fwprintf(dbg, L"sin clases/CDO: %p %p\n", (void*)cb, (void*)cl); fclose(dbg); } return; }
    void** vb = *reinterpret_cast<void***>(cb); void** vl = *reinterpret_cast<void***>(cl);
    MEMORY_BASIC_INFORMATION mb{}; VirtualQuery(vb, &mb, sizeof(mb));
    size_t maxSlots = 400; int last = -1, diffs = 0;
    for (size_t k = 0; k < maxSlots; ++k) {
        MEMORY_BASIC_INFORMATION m1{}, m2{};
        if (!VirtualQuery(vb + k, &m1, sizeof(m1)) || !VirtualQuery(vl + k, &m2, sizeof(m2))) break;
        if (!vb[k] || !vl[k]) break;
        MEMORY_BASIC_INFORMATION mt{}; VirtualQuery(vl[k], &mt, sizeof(mt));
        if (!(mt.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE | PAGE_EXECUTE_READWRITE))) break;   // fin de la tabla
        if (k > 0 && RealFn(vb[k]) != RealFn(vl[k])) { last = (int)k; ++diffs; if (dbg) fwprintf(dbg, L"slot %d distinto: %p -> %p\n", (int)k, RealFn(vb[k]), RealFn(vl[k])); }
    }
    if (dbg) fwprintf(dbg, L"entradas distintas (sin el destructor): %d\n", diffs);
    if (last < 0 || diffs > 3) { if (dbg) { fwprintf(dbg, L"no se identifica Main (distintas %d)\n", diffs); fclose(dbg); } return; }
    DWORD old; VirtualProtect(vl + last, sizeof(void*), PAGE_READWRITE, &old);
    vl[last] = reinterpret_cast<void*>(&HookMain);
    VirtualProtect(vl + last, sizeof(void*), old, &old);
    if (dbg) { fwprintf(dbg, L"Main = slot %d; sustituido\n", last); fclose(dbg); }
}
class FImportModuleCmd : public IModuleInterface { public: virtual void StartupModule() override { InstallCommandletHook(); } };

extern "C" __declspec(dllexport) IModuleInterface* InitializeModule() {
    if (GetEnvironmentVariableW(L"DNLSHARD_JOBS", nullptr, 0) > 0) {
        if (IsCommandletRun()) return new FImportModuleCmd();
        gTimer = SetTimer(nullptr, 0, 1000, &TimerProc);
    }
    return new FImportModule();
}
