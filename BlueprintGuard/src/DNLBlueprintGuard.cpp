// DNLBlueprintGuard — protege los Blueprints «blanqueados» (sacados del juego cocinado, sin grafos) en el editor del DevKit.
// En UE 4.5 el editor llama a UBlueprintGeneratedClass::ConditionalRecompileClass para cada clase de Blueprint que carga y
// recompila su bytecode a partir de los grafos (FKismetEditorUtilities::RecompileBlueprintBytecode). Un Blueprint sin grafos
// se quedaría con las funciones vacías. Este módulo sustituye esa función virtual en las tablas de BlueprintGeneratedClass y
// AnimBlueprintGeneratedClass: si el Blueprint no tiene ningún grafo y conserva bLegacyGeneratedClassIsAuthoritative, no se
// recompila (se usa la clase tal como está guardada, con su bytecode). Los demás Blueprints siguen el camino normal.
// Sin cabeceras de Epic (declaraciones mínimas con los nombres exportados), como DNLReflectionPatch.
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cwchar>
#include <cstdlib>
#include <cstdarg>

class UObject; class UClass;
class UProperty { public: int GetOffset_ForDebug() const; };
enum EFindName { FNAME_Find = 0, FNAME_Add = 1 };
class FName { public: int32_t ComparisonIndex; int32_t DisplayIndex; int32_t Number; FName(const wchar_t* Name, EFindName FindType, bool bUnused); };
class FString { public: wchar_t* Data; int32_t Num; int32_t Max; };
struct FMemory { static void Free(void* Ptr); };
class UObjectBaseUtility { public: FString GetPathName(const UObject* StopOuter) const; };
class UObjectBase { public: UClass* GetClass() const; };
class UStruct { public: UProperty* FindPropertyByName(FName InName) const; };
class UClass { public: static UClass* StaticClass(); UObject* GetDefaultObject(bool bCreateIfNeeded); };
UObject* StaticFindObject(UClass* Class, UObject* InOuter, const wchar_t* Name, bool ExactClass);
static UObject* const ANY_PACKAGE = reinterpret_cast<UObject*>(-1);

class IModuleInterface { public: virtual ~IModuleInterface() {} virtual void StartupModule() {} virtual void PreUnloadCallback() {} virtual void PostLoadCallback() {}
    virtual void ShutdownModule() {} virtual bool SupportsDynamicReloading() { return false; } virtual bool SupportsAutomaticShutdown() { return true; } virtual bool IsGameModule() const { return false; } };

static FILE* gLog = nullptr;
static void Log(const wchar_t* fmt, ...) {
    if (!gLog) { CreateDirectoryW(L"..\\..\\..\\Game\\Saved\\BlueprintGuard", nullptr); _wfopen_s(&gLog, L"..\\..\\..\\Game\\Saved\\BlueprintGuard\\guard.txt", L"w, ccs=UTF-8"); }
    if (!gLog) return; va_list a; va_start(a, fmt); vfwprintf(gLog, fmt, a); va_end(a); fflush(gLog);
}
static UClass* FindClass(const wchar_t* n) { return reinterpret_cast<UClass*>(StaticFindObject(UClass::StaticClass(), ANY_PACKAGE, n, false)); }
static UClass* ClassOf(const void* o) { return reinterpret_cast<const UObjectBase*>(o)->GetClass(); }
static UProperty* Prop(UObject* o, const wchar_t* n) { return reinterpret_cast<UStruct*>(ClassOf(o))->FindPropertyByName(FName(n, FNAME_Find, true)); }
static int ArrayNum(UObject* o, const wchar_t* n) {
    UProperty* p = Prop(o, n); if (!p) return 0;
    return *reinterpret_cast<int32_t*>(reinterpret_cast<char*>(o) + p->GetOffset_ForDebug() + 8);
}
static bool GetBool(UObject* o, const wchar_t* n) {
    UProperty* p = Prop(o, n); if (!p) return false;
    const uint8_t* bp = reinterpret_cast<const uint8_t*>(p) + 0xA8;      // UBoolProperty: FieldSize, ByteOffset, ByteMask, FieldMask
    return (reinterpret_cast<uint8_t*>(o)[p->GetOffset_ForDebug() + bp[1]] & bp[2]) != 0;
}
// Sigue saltos de enlace incremental (E9) y de importación (FF 25) hasta la función real.
static const void* RealFn(const void* p) {
    for (int i = 0; i < 8 && p; ++i) {
        const uint8_t* c = reinterpret_cast<const uint8_t*>(p);
        if (c[0] == 0xE9) p = c + 5 + *reinterpret_cast<const int32_t*>(c + 1);
        else if (c[0] == 0xFF && c[1] == 0x25) p = *reinterpret_cast<const void* const*>(c + 6 + *reinterpret_cast<const int32_t*>(c + 2));
        else break;
    }
    return p;
}

// ¿Es la clase generada de un Blueprint blanqueado? (Blueprint en el mismo paquete, sin grafos, generado = autoritativo)
static bool IsLaunderedClass(UObject* cls) {
    FString s = reinterpret_cast<const UObjectBaseUtility*>(cls)->GetPathName(nullptr);   // /Game/Ruta/X.X_C
    if (!s.Data) return false;
    wchar_t bpPath[1024]; wcsncpy_s(bpPath, s.Data, _TRUNCATE); FMemory::Free(s.Data);
    size_t n = wcslen(bpPath);
    if (n < 3 || wcscmp(bpPath + n - 2, L"_C") != 0) return false;
    bpPath[n - 2] = 0;
    static UClass* bpClass = nullptr; if (!bpClass) bpClass = FindClass(L"Blueprint");
    UObject* bp = StaticFindObject(bpClass, nullptr, bpPath, false);
    if (!bp) return false;
    if (!GetBool(bp, L"bLegacyGeneratedClassIsAuthoritative")) return false;
    static const wchar_t* graphs[] = { L"UbergraphPages", L"FunctionGraphs", L"DelegateSignatureGraphs", L"MacroGraphs", L"IntermediateGeneratedGraphs" };
    for (const wchar_t* g : graphs) if (ArrayNum(bp, g) > 0) return false;
    return true;
}

// --- Blueprints originales protegidos (Config\ProtectedBlueprints.txt) ---------------------------------------------------
// Originales del DevKit de los que dependen Blueprints de Shard blanqueados (antepasados o funciones llamadas). Si se regeneran
// al cargar, sus funciones viejas pasan al paquete transitorio y los hijos blanqueados quedarían apuntando a ellas.
static wchar_t** gProt = nullptr; static int gProtN = 0;
static void LoadProtected() {
    FILE* f = nullptr; _wfopen_s(&f, L"..\\..\\..\\Game\\Plugins\\DNLBlueprintGuard\\Config\\ProtectedBlueprints.txt", L"r, ccs=UTF-8");
    if (!f) { Log(L"sin lista de protegidos\n"); return; }
    static wchar_t line[1024]; int cap = 0;
    while (fgetws(line, 1024, f)) {
        size_t n = wcslen(line); while (n && (line[n - 1] == L'\n' || line[n - 1] == L'\r' || line[n - 1] == L' ')) line[--n] = 0;
        if (!n) continue;
        if (gProtN == cap) { cap = cap ? cap * 2 : 512; gProt = reinterpret_cast<wchar_t**>(realloc(gProt, sizeof(wchar_t*) * cap)); }
        gProt[gProtN++] = _wcsdup(line);
    }
    fclose(f); Log(L"protegidos: %d\n", gProtN);
}
static bool IsProtectedPath(const wchar_t* path) {   // "/Game/X/Y.Y" o "/Game/X/Y.Y_C": se compara el paquete
    const wchar_t* dot = wcschr(path, L'.'); size_t n = dot ? (size_t)(dot - path) : wcslen(path);
    for (int i = 0; i < gProtN; ++i) if (wcslen(gProt[i]) == n && !_wcsnicmp(gProt[i], path, n)) return true;
    return false;
}
static bool IsProtectedObj(UObject* o) {
    FString s = reinterpret_cast<const UObjectBaseUtility*>(o)->GetPathName(nullptr); if (!s.Data) return false;
    bool r = IsProtectedPath(s.Data); FMemory::Free(s.Data); return r;
}

typedef void (*CRCFn)(UObject* self, void* objLoaded);
static CRCFn gOrig[4] = { nullptr }; static int gSkipped = 0;
template <int K> static void HookCRC(UObject* self, void* objLoaded) {
    if (IsLaunderedClass(self) || IsProtectedObj(self)) { if (++gSkipped <= 50) { FString s = reinterpret_cast<const UObjectBaseUtility*>(self)->GetPathName(nullptr); Log(L"sin recompilar: %ls\n", s.Data ? s.Data : L"?"); if (s.Data) FMemory::Free(s.Data); } return; }
    gOrig[K](self, objLoaded);
}

static int PatchVtable(const wchar_t* className, const void* target, void* hook, CRCFn* orig) {
    UClass* c = FindClass(className); if (!c) { Log(L"%ls: clase no encontrada\n", className); return 0; }
    UObject* cdo = c->GetDefaultObject(true); if (!cdo) { Log(L"%ls: sin CDO\n", className); return 0; }
    void** vt = *reinterpret_cast<void***>(cdo); int patched = 0;
    for (int k = 0; k < 400; ++k) {
        MEMORY_BASIC_INFORMATION mi{}; if (!VirtualQuery(vt + k, &mi, sizeof(mi)) || !vt[k]) break;
        MEMORY_BASIC_INFORMATION mt{}; VirtualQuery(vt[k], &mt, sizeof(mt));
        if (!(mt.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE | PAGE_EXECUTE_READWRITE))) break;
        if (RealFn(vt[k]) == target) {
            *orig = reinterpret_cast<CRCFn>(vt[k]);
            DWORD old; VirtualProtect(vt + k, sizeof(void*), PAGE_READWRITE, &old); vt[k] = hook; VirtualProtect(vt + k, sizeof(void*), old, &old);
            Log(L"%ls: ConditionalRecompileClass en la entrada %d sustituida\n", className, k); ++patched; break;
        }
    }
    if (!patched) Log(L"%ls: no se encontró ConditionalRecompileClass en la tabla\n", className);
    return patched;
}

// UBlueprint::RegenerateClass (virtual) -> FBlueprintEditorUtils::RegenerateBlueprintClass, que no regenera si bRecompileOnLoad
// (UBlueprint+0x60, bit 0) está a 0. Para un protegido se pone a 0 durante la llamada y se restaura después.
typedef UClass* (*RegenFn)(UObject* self, UClass* cls, UObject* prevCDO, void* objLoaded);
static RegenFn gOrigRegen[4] = { nullptr }; static int gRegenSkipped = 0;
template <int K> static UClass* HookRegen(UObject* self, UClass* cls, UObject* prevCDO, void* objLoaded) {
    if (!IsProtectedObj(self)) return gOrigRegen[K](self, cls, prevCDO, objLoaded);
    UProperty* p = Prop(self, L"bRecompileOnLoad");
    uint8_t* byte = nullptr; uint8_t mask = 0;
    if (p) { const uint8_t* bp = reinterpret_cast<const uint8_t*>(p) + 0xA8; byte = reinterpret_cast<uint8_t*>(self) + p->GetOffset_ForDebug() + bp[1]; mask = bp[2]; }
    uint8_t saved = byte ? *byte : 0;
    if (byte) *byte &= ~mask;
    UClass* r = gOrigRegen[K](self, cls, prevCDO, objLoaded);
    if (byte) *byte = (*byte & ~mask) | (saved & mask);
    if (++gRegenSkipped <= 20) { FString s = reinterpret_cast<const UObjectBaseUtility*>(self)->GetPathName(nullptr); Log(L"protegido, sin regenerar: %ls\n", s.Data ? s.Data : L"?"); if (s.Data) FMemory::Free(s.Data); }
    return r;
}
static int PatchRegen(const wchar_t* className, const void* target, void* hook, RegenFn* orig) {
    UClass* c = FindClass(className); if (!c) return 0;
    UObject* cdo = c->GetDefaultObject(true); if (!cdo) return 0;
    void** vt = *reinterpret_cast<void***>(cdo);
    for (int k = 0; k < 400; ++k) {
        MEMORY_BASIC_INFORMATION mt{}; if (!vt[k] || !VirtualQuery(vt[k], &mt, sizeof(mt)) || !(mt.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE | PAGE_EXECUTE_READWRITE))) break;
        if (RealFn(vt[k]) == target) {
            *orig = reinterpret_cast<RegenFn>(vt[k]);
            DWORD old; VirtualProtect(vt + k, sizeof(void*), PAGE_READWRITE, &old); vt[k] = hook; VirtualProtect(vt + k, sizeof(void*), old, &old);
            Log(L"%ls: RegenerateClass en la entrada %d sustituida\n", className, k); return 1;
        }
    }
    Log(L"%ls: RegenerateClass no encontrada\n", className); return 0;
}

static void Install() {
    if (GetEnvironmentVariableW(L"DNLGUARD_DISABLE", nullptr, 0) > 0) { Log(L"desactivado por DNLGUARD_DISABLE\n"); return; }
    LoadProtected();
    const void* regen = RealFn(reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleW(L"UE4Editor-Engine.dll"),
        "?RegenerateClass@UBlueprint@@UEAAPEAVUClass@@PEAV2@PEAVUObject@@AEAV?$TArray@PEAVUObject@@VFDefaultAllocator@@@@@Z")));
    if (regen) {
        PatchRegen(L"Blueprint", regen, reinterpret_cast<void*>(&HookRegen<0>), &gOrigRegen[0]);
        PatchRegen(L"AnimBlueprint", regen, reinterpret_cast<void*>(&HookRegen<1>), &gOrigRegen[1]);
        PatchRegen(L"LevelScriptBlueprint", regen, reinterpret_cast<void*>(&HookRegen<2>), &gOrigRegen[2]);
    } else Log(L"UBlueprint::RegenerateClass no exportada\n");
    const void* target = RealFn(reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleW(L"UE4Editor-Engine.dll"),
        "?ConditionalRecompileClass@UBlueprintGeneratedClass@@UEAAXPEAV?$TArray@PEAVUObject@@VFDefaultAllocator@@@@@Z")));
    if (!target) { Log(L"ConditionalRecompileClass no exportada; sin protección\n"); return; }
    PatchVtable(L"BlueprintGeneratedClass", target, reinterpret_cast<void*>(&HookCRC<0>), &gOrig[0]);
    PatchVtable(L"AnimBlueprintGeneratedClass", target, reinterpret_cast<void*>(&HookCRC<1>), &gOrig[1]);
    PatchVtable(L"WidgetBlueprintGeneratedClass", target, reinterpret_cast<void*>(&HookCRC<2>), &gOrig[2]);
}

class FGuardModule : public IModuleInterface { public: virtual void StartupModule() override { Install(); } };
extern "C" __declspec(dllexport) IModuleInterface* InitializeModule() { return new FGuardModule(); }
