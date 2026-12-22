// DNL Mod Loader 1.2: repara la carga de mods del Dark and Light final (build 4388726): el juego (DNL.exe, marca 5DC9271D) y el
// servidor dedicado (DNLServer.exe, marca 5DC92A95). Entra como version.dll (sus funciones se reenvían a la copia del sistema) y
// solo actúa dentro de esos dos ejecutables, con una tabla de direcciones para cada uno (las del servidor salen de
// tools\map_server*.py, que las busca comparando el código con el de DNL.exe).
//
// Qué arregla:
//  1. Mods con ID de Workshop >= 2^31: el juego los descarta antes de UShooterEngine::LoadGameMods. El cargador los añade a la lista
//     (ID real), corrige la carpeta (%lld -> %d: el juego los instala en Content\Mods\<ID como int32 con signo>) y el nombre del
//     paquete de datos (LoadGameMods lo forma con un puntero en lugar del ID; los mods registrados al arrancar cargan igual, los
//     añadidos no). Así sus PrimalGameData se fusionan (Remap_*, Additional*...).
//  2. Árbol tecnológico: los mods guardan sus ramas en ModTechTreeArray de su *GameDataPlus*, que el juego nunca carga, y la pestaña
//     TechMod no funciona en el juego final. El cargador carga esos GameDataPlus y añade sus ramas como categorías de TechGame,
//     quita recompensas vacías, da IndexID nuevos y estables a los rangos repetidos y enlaza cada recompensa con su engrama.
//
// Registro: DNL\Saved\DNLModLoader\loader.log. Para desactivarlo: fichero DNLModLoader.disable junto a DNL.exe.
// Historia y direcciones: README.md; la versión 0.6.5 con todos los diagnósticos está en Staging\DNLModLoader_versions.
#include <windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")
#include <cstdio>
#include <cstdint>
#include <cwchar>
#include <ctime>
#include <cmath>
#include <intrin.h>
#include "version_exports.h"

static const wchar_t* kVersion = L"1.27";
static FILE* gLog = nullptr;
static CRITICAL_SECTION gLogLock;
static char* gBase = nullptr;

static void Log(const wchar_t* fmt, ...) {
    if (!gLog) return;
    EnterCriticalSection(&gLogLock);
    SYSTEMTIME t; GetLocalTime(&t);
    fwprintf(gLog, L"[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, fmt); vfwprintf(gLog, fmt, a); va_end(a);
    fwprintf(gLog, L"\n"); fflush(gLog);
    LeaveCriticalSection(&gLogLock);
}

// ---------------- Direcciones (RVA) de cada ejecutable ----------------
struct Addrs {
    const wchar_t* exe; DWORD stamp;
    const wchar_t* cfg;      // carpeta de Saved\Config con su GameUserSettings.ini (el servidor dedicado usa la suya)
    DWORD loadMods;         // UShooterEngine::LoadGameMods(const TArray<FModInfo>&, bool), virtual
    DWORD loadModsSlot;      // su entrada en la tabla virtual del motor (+0x210)
    DWORD loadModsSkip;      // "jle" que se salta GEngine->LoadGameMods si la lista filtrada del juego está vacía
    const char* skipHex;     // bytes esperados ahí (los 2 primeros son el jle que se anula)
    DWORD loadPackageAsync;  // LoadPackageAsync(const FString& Name, ...)
    DWORD techInit;          // construcción del árbol (rcx = PrimalGameData; marca en +0x3C68)
    const char* techInitHex; int techInitStolen;   // prólogo que se mueve al trampolín (sin direcciones relativas)
    DWORD staticLoadObject, gEngine, gMalloc;
    DWORD objectClass;       // UObject::StaticClass; 0 = se busca desde la clase del motor
    DWORD probe;             // comprobación extra de versión ("lea rdx, [rip+...]")
    DWORD fmt[4];            // "%s/Mods/%lld" x2, "/Game/Mods/%lld" x2
    DWORD savePetCheck, savePetErr7, savePetErr, savePetOk, petErrGlobal;   // ver PatchReviveCapture
    DWORD dinoFlagsOff, reviveBusyOff;   // PrimalDinoCharacter: marca 0x200 de la comprobación original y bIsReviveBusy (bit 2)
    DWORD tradeCall;         // el «call FindItemOfTemplate» de BPGetItemOfTemplate (llamada desde Blueprint): aviso del mod
    DWORD tradeFind;         // UPrimalInventoryComponent::FindItemOfTemplate (destino original de esa llamada)
    DWORD tradeRefresh;      // UPrimalInventoryComponent_Trade::RefreshInitInventory (rehace la tienda desde NpcTradeInventorySet)
    DWORD tradeLists;        // offset de las dos listas de la tienda (+0, +0x10) y de NpcTradeInventorySet (+0x20)
    // 1.4 (CF-021 y CF-016): ver PatchElementAndStaff. Tablas virtuales (de tools\find_class_vtable.py) y lo esperado en cada entrada.
    DWORD itemVt, essVt;     // UPrimalItem y UPrimalItemResource_FlameArmorElement_Base
    DWORD essUsed, essCanUse, itemEquipped, itemUnequipped;   // entradas 98, 110 (esencia) y 65, 67 (objeto)
    DWORD isFlameArmor;      // bool (UObject*): IsA(UPrimalItem_FlameArmor_Base), la que usa la propia esencia
    DWORD incQty;            // UPrimalItem::IncrementItemQuantity(int, bool x5)
    DWORD resetStaff;        // UPrimalItem::ResetUSStaffItemQuality
    DWORD getOwner, castChar;   // UPrimalItem::GetOwnerActor y el Cast<> a personaje que usa ServerUseWeaponItem
    DWORD roleOff, curWeaponOff, assocItemOff;   // AActor::Role, PrimalCharacter::CurrentWeapon, ShooterWeapon::AssociatedPrimalItem
    // 1.5: ver PatchAlliances, PatchCombatMusic, PatchQuestGuide y PatchConsole. 0 = no existe en este ejecutable.
    DWORD areTribesAllied;   // AShooterGameMode::AreTribesAllied(int, int) (15 bytes de prólogo movibles)
    DWORD newAllianceCall;   // el «call [rax+0x890]» (ServerTribeRequestNewAlliance_Implementation) de su exec
    DWORD combatMusic, dayNightInfo;   // UPrimalGameData::GetCombatMusic(UObject* contexto) y la función que da el ciclo de día
    DWORD execCmd;           // UKismetSystemLibrary::ExecuteConsoleCommand (15 bytes de prólogo movibles)
    DWORD guide[3];          // los tres «mov byte [..], visibilidad» con los que InfoWindowHUD muestra TaskPermanentTxt
    // 1.6: AShooterPlayerController::OnToggleInGameMenu (lo que hace ESC). Orden «CF.OpenMenu» (tecla N de Teams).
    DWORD toggleMenu;
    // 1.7 (Teams de Community Fixes, ver PatchTeams): AShooterGameMode::AdjustDamage, las dos funciones «¿es de este equipo?» (estructuras y
    // personajes/criaturas), AActor::TargetingTeam y, solo en el servidor, el ExecuteConsoleCommand que el compilador metió en su exec.
    DWORD adjustDamage, leafStruct, leafChar, teamOff, execInline;
};
static const Addrs kGame = { L"DNL.exe", 0x5DC9271D, L"WindowsNoEditor",
    0x4E5010, 0x2EC4E70, 0x1801982, "7e20488d55c0e8", 0xE3F720, 0x2C28C0, "488bc45553488d68a14881ecd8000000", 16,
    0xE9EC70, 0x329A698, 0x327DA90, 0x3331DD0, 0x4E55AA, { 0x28C53E8, 0x28C5418, 0x28C5438, 0x28C5320 },
    0x4B197F, 0x4B18EE, 0x4B18F9, 0x4B199B, 0x323D5B8, 0x16F0, 0x16FC,
    0x2F5B21, 0x2E44C0, 0x2FC890, 0x510,
    0x2E852F8, 0x2E85A68, 0x338310, 0x338350, 0x311D70, 0x312580, 0x153210, 0x31DD60, 0x3313D0, 0x3149E0, 0x1479C0,
    0x140, 0x1068, 0x558,
    0x52C9A0, 0xBDDC5D, 0x2C4C90, 0x2CD2D0, 0x16334A0, { 0x1AF971, 0x1B04B4, 0x565A67 }, 0x58CD20,
    0x529140, 0x4424F0, 0x212310, 0x21C, 0 };
static const Addrs kServer = { L"DNLServer.exe", 0x5DC92A95, L"WindowsServer",
    0x54EAE0, 0x2A69E48, 0x167CAD1, "7e718b35", 0xE8B0C0, 0x3293E0, "4c8bdc5553498dab18fbffff4881ecd8050000", 19,
    0xEE8910, 0x2E03478, 0x2DE6898, 0, 0x54F07A, { 0x2606EA8, 0x2606EE8, 0x2606F10, 0x26071D0 },
    0x51D26F, 0x51D1DE, 0x51D1E9, 0x51D28B, 0x2DA65B8, 0x17B0, 0x17BC,
    0xC7583E, 0x34A420, 0x3618D0, 0x5D8,
    0x2A2AB18, 0x2A2A3A8, 0x39C780, 0x39C7C0, 0x3767A0, 0x377070, 0x1B7BB0, 0x382220, 0x395950, 0x379570, 0x1AC230,
    0x200, 0x1128, 0x618,
    0x5934A0, 0xC3A02D, 0, 0, 0, { 0, 0, 0 }, 0,
    0x58FF80, 0x4AD3E0, 0x276F00, 0x2DC, 0x1959486 };
static const Addrs* A = nullptr;

// ---------------- Utilidades ----------------
struct RawArray { char* Data; int32_t Num; int32_t Max; };
struct FStr { wchar_t* Data; int32_t Num; int32_t Max; };
static int HexToBytes(const char* hex, unsigned char* out) { int n = 0; for (; hex[0] && hex[1]; hex += 2) { unsigned v; sscanf_s(hex, "%2x", &v); out[n++] = (unsigned char)v; } return n; }
static bool Readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION m;
    if (!p || !VirtualQuery(p, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return (const char*)p + n <= (const char*)m.BaseAddress + m.RegionSize;
}
static uint64_t Q(const void* p) { return Readable(p, 8) ? *(const uint64_t*)p : 0; }
static uint64_t Globals() { return Q((void*)(Q(gBase + A->gEngine) + 0x1D0)); }     // UPrimalGlobals
static void ExeDir(wchar_t* out) { GetModuleFileNameW(nullptr, out, MAX_PATH); if (wchar_t* s = wcsrchr(out, L'\\')) *s = 0; }
// 1.12: ajustes nuevos de PURE PvP. Se leen donde los pone el PDF (Game.ini, [/script/dnl.shootergamemode]) y, si no están, de
// GameUserSettings.ini [ServerSettings]. Devuelve 'def' si no están en ninguno.
static void PvPSetting(const wchar_t* key, const wchar_t* def, wchar_t* out, int max);
static int gPawnPSOff = -1, gLoginOff = -1; static double gLoginProtect = 0.0;
static void* gStationCls[2] = {};   // 1.19: Spell Generator y Magic Ammo Hub: el cargador les da PickupGivesItem, pero siguen la regla de tiempo
static bool IsPetrified(void* ch);
static bool WriteCode(void* p, const void* bytes, size_t n); static bool RawWrite(void* p, const void* bytes, size_t n);

static bool CheckVersion() {
    struct Probe { DWORD rva; const char* hex; };
    const Probe probes[] = {
        { A->probe, "488d15" }, { A->loadMods, "4c8bdc4588431849895310554157498dab28feffff4881ec" },
    };
    for (const Probe& p : probes) { unsigned char w[64]; int n = HexToBytes(p.hex, w); if (memcmp(gBase + p.rva, w, n) != 0) return false; }
    return true;
}

// Sustituye los primeros bytes de una función por un salto a 'target', tras comprobar que son los esperados. Si 'trampOut' no es
// nulo, crea un trampolín con las instrucciones movidas (sin direcciones relativas a RIP) y un salto de vuelta.
static bool PatchJump(DWORD rva, const char* expectedHex, void* target, int stolen, void** trampOut) {
    unsigned char want[32]; int n = HexToBytes(expectedHex, want);
    unsigned char* p = (unsigned char*)gBase + rva;
    if (memcmp(p, want, n) != 0) { Log(L"  bytes inesperados en %X: no se engancha", rva); return false; }
    if (trampOut) {
        unsigned char* t = (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!t) return false;
        memcpy(t, p, stolen);
        t[stolen] = 0xFF; t[stolen + 1] = 0x25; *(uint32_t*)(t + stolen + 2) = 0; *(uint64_t*)(t + stolen + 6) = (uint64_t)(p + stolen);
        *trampOut = t;
    }
    DWORD old; if (!VirtualProtect(p, stolen, PAGE_EXECUTE_READWRITE, &old)) return false;
    p[0] = 0xFF; p[1] = 0x25; *(uint32_t*)(p + 2) = 0; *(uint64_t*)(p + 6) = (uint64_t)target;
    for (int i = 14; i < stolen; ++i) p[i] = 0xCC;
    VirtualProtect(p, stolen, old, &old); FlushInstructionCache(GetCurrentProcess(), p, stolen);
    return true;
}

// ---------------- 1. Mods con ID alto ----------------
static const int kModInfoSize = 0x30;   // FModInfo: ID (uint64) en +0; el resto queda a cero
// 1.14: al unirse a un servidor, la lista buena es la que envía el servidor (UPendingNetGame, ver OnServerMods), no el ActiveMods local.
static uint64_t gServerMods[64]; static int gNumServerMods = 0; static bool gJoining = false;
static int ReadActiveMods(uint64_t* out, int maxIds) {
    if (gJoining) { int n = gNumServerMods < maxIds ? gNumServerMods : maxIds; memcpy(out, gServerMods, (size_t)n * 8); return n; }
    wchar_t ini[MAX_PATH]; ExeDir(ini);
    wcscat_s(ini, L"\\..\\..\\Saved\\Config\\"); wcscat_s(ini, A->cfg); wcscat_s(ini, L"\\GameUserSettings.ini");
    wchar_t buf[4096] = { 0 };
    GetPrivateProfileStringW(L"ServerSettings", L"ActiveMods", L"", buf, 4096, ini);
    // Servidores dedicados: también "?ActiveMods=1,2" o "-ActiveMods=1,2" en la línea de comandos (se suman a los del .ini).
    if (const wchar_t* cl = GetCommandLineW()) {
        for (const wchar_t* p = cl; (p = wcsstr(p, L"ActiveMods=")) != nullptr; ) {
            p += 11; size_t len = wcslen(buf);
            if (len && len < 4000) wcscat_s(buf, L",");
            for (size_t k = wcslen(buf); k < 4090 && ((*p >= L'0' && *p <= L'9') || *p == L','); ++p) { buf[k++] = *p; buf[k] = 0; }
        }
    }
    int n = 0; wchar_t* ctx = nullptr;
    for (wchar_t* tok = wcstok_s(buf, L", ", &ctx); tok && n < maxIds; tok = wcstok_s(nullptr, L", ", &ctx)) {
        uint64_t id = _wcstoui64(tok, nullptr, 10); bool dup = false;
        for (int i = 0; i < n; ++i) if (out[i] == id) dup = true;
        if (id && !dup) out[n++] = id;
    }
    return n;
}
static bool ModFolderReady(long long folder) {
    wchar_t f[MAX_PATH]; ExeDir(f);
    wchar_t p[MAX_PATH]; swprintf_s(p, L"%s\\..\\..\\Content\\Mods\\%lld\\modmeta.info", f, folder);
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}
static long long gAdded[16]; static volatile LONG gNumAdded = 0;   // carpetas (ID con signo) de los mods añadidos
// Lista propia para LoadGameMods: la del juego (copia superficial, sin tocarla) más los mods con ID alto que faltan.
static bool BuildModList(const RawArray* orig, RawArray* mine) {
    uint64_t active[64]; int na = ReadActiveMods(active, 64);
    int origNum = (orig && orig->Num > 0 && orig->Num < 1000) ? orig->Num : 0;
    for (int k = 0; k < origNum && k < 16; ++k) Log(L"  en la lista del juego: %llu", (unsigned long long)Q(orig->Data + k * kModInfoSize));
    uint64_t add[64]; int nadd = 0;
    gNumAdded = 0;
    for (int i = 0; i < na; ++i) {
        if (active[i] < 0x80000000ull || active[i] > 0xFFFFFFFFull) continue;
        uint32_t low = (uint32_t)active[i]; bool present = false;
        for (int k = 0; k < origNum; ++k) if ((uint32_t)Q(orig->Data + k * kModInfoSize) == low) present = true;
        long long folder = (long long)(int32_t)low;
        // Ya en la lista (el servidor dedicado no los quita): no se añade, pero su nombre de datos también se corrige.
        if (present) { if (gNumAdded < 16 && ModFolderReady(folder)) gAdded[gNumAdded++] = folder; continue; }
        if (!ModFolderReady(folder)) { Log(L"  mod %llu: no está instalado (falta Content\\Mods\\%lld\\modmeta.info)", (unsigned long long)active[i], folder); continue; }
        add[nadd++] = active[i];
        if (gNumAdded < 16) gAdded[gNumAdded++] = folder;
        Log(L"  mod %llu: añadido a la carga (carpeta %lld)", (unsigned long long)active[i], folder);
    }
    if (!nadd) return false;   // sin nada que añadir se usa la lista del juego (gAdded puede tener los ya presentes)
    int total = origNum + nadd;
    char* data = (char*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (size_t)total * kModInfoSize);
    if (!data) return false;
    if (origNum) memcpy(data, orig->Data, (size_t)origNum * kModInfoSize);
    for (int i = 0; i < nadd; ++i) *(uint64_t*)(data + (origNum + i) * kModInfoSize) = add[i];
    mine->Data = data; mine->Num = total; mine->Max = total;
    return true;
}

// Formatos de carpeta que solo usa LoadGameMods: "%lld" -> "%d" (idéntico para ID bajos; carpeta real para los altos).
static bool PatchFolderFormats() {
    struct FormatPatch { DWORD rva; const wchar_t* expected; const wchar_t* replacement; };
    const FormatPatch formats[] = {
        { A->fmt[0], L"%s/Mods/%lld", L"%s/Mods/%d" }, { A->fmt[1], L"%s/Mods/%lld", L"%s/Mods/%d" },
        { A->fmt[2], L"/Game/Mods/%lld", L"/Game/Mods/%d" }, { A->fmt[3], L"/Game/Mods/%lld", L"/Game/Mods/%d" },
    };
    for (const FormatPatch& p : formats)
        if (wcscmp((const wchar_t*)(gBase + p.rva), p.expected) != 0) { Log(L"  el texto en %X no es el esperado", p.rva); return false; }
    for (const FormatPatch& p : formats) {
        wchar_t* s = (wchar_t*)(gBase + p.rva); size_t n = (wcslen(p.expected) + 1) * sizeof(wchar_t);
        DWORD old; if (!VirtualProtect(s, n, PAGE_READWRITE, &old)) return false;
        memset(s, 0, n); wcscpy_s(s, wcslen(p.expected) + 1, p.replacement);
        VirtualProtect(s, n, old, &old);
    }
    return true;
}

// Nombre del paquete de datos de los mods añadidos: solo durante LoadGameMods, "/Game/Mods/<basura>/<datos>" -> "/Game/Mods/<ID con
// signo>/<datos>" si ese fichero existe en la carpeta de uno de los mods añadidos.
static volatile LONG gInLoadMods = 0;
static wchar_t gFixedName[512]; static FStr gFixedStr;
static void* FixPackageName(void* nameArg) {
    if (!gInLoadMods) return nullptr;
    __try {
        FStr* n = (FStr*)nameArg;
        if (!Readable(n, 16) || !n->Data || n->Num <= 1 || n->Num > 400 || !Readable(n->Data, n->Num * 2)) return nullptr;
        if (wcsncmp(n->Data, L"/Game/Mods/", 11) != 0) return nullptr;
        const wchar_t* base = wcsrchr(n->Data, L'/') + 1;
        static int seen = 0; if (seen++ < 8) Log(L"  paquete pedido: %.200s", n->Data);
        wchar_t exe[MAX_PATH]; ExeDir(exe);
        for (LONG i = 0; i < gNumAdded; ++i) {
            wchar_t f[MAX_PATH]; swprintf_s(f, L"%s\\..\\..\\Content\\Mods\\%lld\\%s.uasset", exe, gAdded[i], base);
            if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) continue;
            int len = swprintf_s(gFixedName, L"/Game/Mods/%lld/%s", gAdded[i], base);
            if (len <= 0) return nullptr;
            gFixedStr.Data = gFixedName; gFixedStr.Num = len + 1; gFixedStr.Max = 512;
            Log(L"  datos generales: %s", gFixedName);
            return &gFixedStr;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return nullptr;
}
// Puente en código máquina para LoadPackageAsync: guarda rcx, rdx, r8 y r9, llama a FixPackageName(rcx) y, si devuelve un nombre,
// lo pone en rcx; después salta a la función original sin tocar los argumentos de pila.
static bool InstallNameFix() {
    static const unsigned char code[] = {
        0x51, 0x52, 0x41, 0x50, 0x41, 0x51,             // push rcx, rdx, r8, r9
        0x48, 0x83, 0xEC, 0x28,                         // sub rsp, 28h
        0xFF, 0x15, 24, 0, 0, 0,                        // call [FixPackageName]
        0x48, 0x83, 0xC4, 0x28,                         // add rsp, 28h
        0x41, 0x59, 0x41, 0x58, 0x5A, 0x59,             // pop r9, r8, rdx, rcx
        0x48, 0x85, 0xC0,                               // test rax, rax
        0x48, 0x0F, 0x45, 0xC8,                         // cmovnz rcx, rax
        0xFF, 0x25, 9, 0, 0, 0,                         // jmp [trampolín]
        0xCC };
    unsigned char* stub = (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) return false;
    memcpy(stub, code, sizeof code);
    *(void**)(stub + 40) = (void*)&FixPackageName;
    return PatchJump(A->loadPackageAsync, "48895c2408488974241048897c2420", stub, 15, (void**)(stub + 48));
}

// ---------------- 2. Árbol tecnológico ----------------
// PrimalGameDataPlus activo: PrimalGlobals +0x70, si no +0x68. TechTreeManager (+0x48): GameTechTreeArray.TechTreeArray en Plus +0x80
// y ModTechTreeArray.TechTreeArray en +0xA0. Categoría (TechnologyTreeAssemble) 0x120 -> grupos TechTreeArr +0x110 (0xD8) ->
// rangos +0xC0 (TechnicTreeInfo, 0x88: BluePrintInfoClasses +0x28, IndexID +0x38, NeedOwerTech +0x68) -> recompensas (0x20:
// EngramBlueprintClasse +0, EngramTechEntrie +8, NeedOwerIndex +0x10).
typedef void* (*StaticLoadObjectFn)(void* cls, void* outer, const wchar_t* name, const wchar_t* file, uint32_t flags, void* sandbox, bool reconcile);
static const int kTreeElem = 0x120, kGroupElem = 0xD8, kRankElem = 0x88, kModTree = 0xA0, kGameTree = 0x80;
struct ModPlus { void* cdo; wchar_t path[300]; long long folder; };
static ModPlus gPlus[32]; static int gNumPlus = 0; static bool gPlusMoved = false;
static uint64_t gTreeTarget = 0; static int gModCatStart = 0, gModCatCount = 0;

static void FindPlusFiles(const wchar_t* dir, const wchar_t* rel, wchar_t found[][MAX_PATH], int& n, int maxN) {
    wchar_t pat[MAX_PATH]; swprintf_s(pat, L"%s\\*", dir);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        wchar_t sub[MAX_PATH], subRel[MAX_PATH];
        swprintf_s(sub, L"%s\\%s", dir, fd.cFileName);
        swprintf_s(subRel, L"%s%s%s", rel, rel[0] ? L"/" : L"", fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) FindPlusFiles(sub, subRel, found, n, maxN);
        else if (n < maxN && wcsstr(fd.cFileName, L"GameDataPlus") && wcsstr(fd.cFileName, L".uasset")) {
            wcscpy_s(found[n], subRel); *wcsrchr(found[n], L'.') = 0; ++n;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static void* UObjectClass() {
    void* c = A->objectClass ? (void*)Q(gBase + A->objectClass) : nullptr;
    if (c) return c;
    uint64_t cls = Q((void*)(Q(gBase + A->gEngine) + 0x10));
    while (cls && Q((void*)(cls + 0x30))) cls = Q((void*)(cls + 0x30));
    return (void*)cls;
}
// Carga (una vez por sesión) el objeto por defecto del *GameDataPlus* de cada mod activo. Se llama desde LoadGameMods, nunca durante
// la carga asíncrona del mapa (la 0.6.2 lo hacía en la primera construcción del árbol y el juego se cerraba).
static void PreloadModPlus() {
    if (gPlusMoved) return;   // 1.14: hasta que se añadan al árbol se pueden sumar los de otra lista (menú, o servidor al que se une)
    uint64_t active[64]; int na = ReadActiveMods(active, 64);
    wchar_t exe[MAX_PATH]; ExeDir(exe);
    void* objCls = UObjectClass();
    StaticLoadObjectFn load = (StaticLoadObjectFn)(gBase + A->staticLoadObject);
    for (int i = 0; i < na && gNumPlus < 32; ++i) {
        long long folder = (long long)(int32_t)(uint32_t)active[i];
        bool have = false; for (int k = 0; k < gNumPlus; ++k) if (gPlus[k].folder == folder) have = true;
        if (have) continue;
        wchar_t dir[MAX_PATH]; swprintf_s(dir, L"%s\\..\\..\\Content\\Mods\\%lld", exe, folder);
        wchar_t found[4][MAX_PATH]; int n = 0; FindPlusFiles(dir, L"", found, n, 4);
        for (int k = 0; k < n && gNumPlus < 32; ++k) {
            const wchar_t* base = wcsrchr(found[k], L'/'); base = base ? base + 1 : found[k];
            ModPlus& m = gPlus[gNumPlus];
            swprintf_s(m.path, L"/Game/Mods/%lld/%s.Default__%s_C", folder, found[k], base);
            m.cdo = load(objCls, nullptr, m.path, nullptr, 0, nullptr, true);
            m.folder = folder;
            RawArray* src = m.cdo ? (RawArray*)((char*)m.cdo + kModTree) : nullptr;
            Log(L"  árbol del mod %llu: %s (%d ramas)", (unsigned long long)active[i], m.cdo ? L"cargado" : L"no se pudo cargar",
                src && Readable(src, 16) ? src->Num : 0);
            if (m.cdo) ++gNumPlus;
        }
    }
}

struct IdSet { int v[4096]; int n; bool has(int x) const { for (int i = 0; i < n; ++i) if (v[i] == x) return true; return false; } void add(int x) { if (n < 4096) v[n++] = x; } };
static IdSet gUsedIds;
template <typename F> static void ForEachRank(RawArray* cats, int first, int count, F f) {
    for (int c = first; c < first + count && c < cats->Num; ++c) {
        RawArray* groups = (RawArray*)(cats->Data + (size_t)c * kTreeElem + 0x110);
        for (int g = 0; g < groups->Num; ++g) {
            RawArray* ranks = (RawArray*)(groups->Data + (size_t)g * kGroupElem + 0xC0);
            for (int r = 0; r < ranks->Num; ++r) f(ranks->Data + (size_t)r * kRankElem);
        }
    }
}
// Quita recompensas vacías y da IndexID nuevos (1000000 + (ID del mod mod 1000) * 1000 + (IndexID mod 1000), subiendo si está
// ocupado) a los rangos que chocan con el juego o con un mod anterior. NeedOwerTech del mismo mod se actualiza igual.
static void CleanModBranches(RawArray* src, long long folder) {
    int oldIds[256], newIds[256], nMap = 0, removed = 0;
    ForEachRank(src, 0, src->Num, [&](char* rank) {
        RawArray* bps = (RawArray*)(rank + 0x28);
        int w = 0;
        for (int b = 0; b < bps->Num; ++b) {
            char* e = bps->Data + (size_t)b * 0x20;
            if (!*(uint64_t*)e) { ++removed; continue; }
            if (w != b) memcpy(bps->Data + (size_t)w * 0x20, e, 0x20);
            ++w;
        }
        bps->Num = w;
        int id = *(int*)(rank + 0x38);
        if (gUsedIds.has(id) && nMap < 256) {
            int nid = 1000000 + (int)((uint32_t)folder % 1000) * 1000 + (id % 1000 + 1000) % 1000;
            while (gUsedIds.has(nid)) ++nid;
            oldIds[nMap] = id; newIds[nMap] = nid; ++nMap;
            *(int*)(rank + 0x38) = nid; id = nid;
        }
        gUsedIds.add(id);
    });
    if (nMap) ForEachRank(src, 0, src->Num, [&](char* rank) {
        RawArray* need = (RawArray*)(rank + 0x68);
        for (int k = 0; k < need->Num; ++k) {
            int* p = (int*)(need->Data + (size_t)k * 4);
            for (int m = 0; m < nMap; ++m) if (*p == oldIds[m]) { *p = newIds[m]; break; }
        }
    });
    for (int m = 0; m < nMap; ++m) Log(L"    rango %d ocupado: ahora es %d", oldIds[m], newIds[m]);
    if (removed) Log(L"    %d recompensas vacías quitadas", removed);
}
typedef void* (*ReallocFn)(void* self, void* ptr, size_t size, uint32_t align);
// Lista nueva (GMalloc->Realloc(nullptr, ...)) con lo que tenía 'dst' más 'extra' elementos; el bloque antiguo NO se libera, por si
// algo guardó punteros a las categorías oficiales.
static bool GrowList(RawArray* dst, int extra) {
    void* gmalloc = (void*)Q(gBase + A->gMalloc);
    if (!gmalloc) return false;
    ReallocFn realloc_ = (ReallocFn)(*(void***)gmalloc)[0x20 / 8];
    int newMax = dst->Num + extra;
    char* block = (char*)realloc_(gmalloc, nullptr, (size_t)newMax * kTreeElem, 0);
    if (!block) return false;
    if (dst->Num) memcpy(block, dst->Data, (size_t)dst->Num * kTreeElem);
    dst->Data = block; dst->Max = newMax;
    return true;
}
static uint64_t ActivePlus() { uint64_t g = Globals(); uint64_t p = Q((void*)(g + 0x70)); return p ? p : Q((void*)(g + 0x68)); }
// Añade las ramas de los mods como categorías de TechGame del Plus activo (una vez). Si después el Plus activo cambia (otro mapa con
// su propio Plus), mueve las categorías de los mods al nuevo.
static void InjectModBranches() {
    uint64_t target = ActivePlus();
    if (!target) return;
    RawArray* dst = (RawArray*)(target + kGameTree);
    if (gPlusMoved) {
        if (target == gTreeTarget || !gModCatCount || !Readable((void*)gTreeTarget, kGameTree + 16)) return;
        RawArray* old = (RawArray*)(gTreeTarget + kGameTree);
        if (old->Num != gModCatStart + gModCatCount) return;
        if (!GrowList(dst, gModCatCount)) return;
        memcpy(dst->Data + (size_t)dst->Num * kTreeElem, old->Data + (size_t)gModCatStart * kTreeElem, (size_t)gModCatCount * kTreeElem);
        old->Num = gModCatStart;
        gModCatStart = dst->Num; dst->Num += gModCatCount; gTreeTarget = target;
        Log(L"  árbol: categorías de los mods pasadas al nuevo PrimalGameDataPlus (%d)", gModCatCount);
        return;
    }
    if (!gNumPlus) return;
    gPlusMoved = true;
    gUsedIds.n = 0;
    ForEachRank(dst, 0, dst->Num, [&](char* rank) { gUsedIds.add(*(int*)(rank + 0x38)); });
    int extra = 0;
    for (int i = 0; i < gNumPlus; ++i) {
        RawArray* s = (RawArray*)((char*)gPlus[i].cdo + kModTree);
        if (!Readable(s, 16) || s->Num <= 0 || s->Num > 64) continue;
        Log(L"  árbol: ramas de %s", gPlus[i].path);
        CleanModBranches(s, gPlus[i].folder);
        extra += s->Num;
    }
    if (!extra || !GrowList(dst, extra)) { Log(L"  árbol: no se añadió ninguna categoría"); return; }
    gTreeTarget = target; gModCatStart = dst->Num;
    for (int i = 0; i < gNumPlus; ++i) {
        RawArray* src = (RawArray*)((char*)gPlus[i].cdo + kModTree);
        if (!Readable(src, 16) || src->Num <= 0 || src->Num > 64 || dst->Num + src->Num > dst->Max) continue;
        memcpy(dst->Data + (size_t)dst->Num * kTreeElem, src->Data, (size_t)src->Num * kTreeElem);
        dst->Num += src->Num;
        src->Num = 0;                    // las ramas pasan a ser del Plus activo: el objeto del mod ya no las destruye
    }
    gModCatCount = dst->Num - gModCatStart;
    Log(L"  árbol: %d categorías de mods añadidas a TechGame (total %d)", gModCatCount, dst->Num);
}
// Enlaza EngramTechEntrie (+8) de cada recompensa con el engrama que la construcción creó en el PrimalGameData activo (+0x1068,
// número en +0x1070; el campo +0x10 del rango queda en +0xAC del engrama). En las categorías de los mods se enlaza siempre (los
// datos del juego pueden cambiar al cargar otra partida); en las oficiales solo si está vacío.
static void LinkRewardEngrams() {
    uint64_t g = Globals();
    uint64_t gd = Q((void*)(g + 0x30)); if (!gd) gd = Q((void*)(g + 0x28));
    uint64_t plus = ActivePlus();
    if (!gd || !plus) return;
    RawArray* eng = (RawArray*)(gd + 0x1068);
    RawArray* cats = (RawArray*)(plus + kGameTree);
    int linked = 0, missing = 0;
    for (int c = 0; c < cats->Num; ++c) {
        bool modCat = plus == gTreeTarget && c >= gModCatStart && c < gModCatStart + gModCatCount;
        ForEachRank(cats, c, 1, [&](char* rank) {
            int key = *(int*)(rank + 0x10);
            RawArray* bps = (RawArray*)(rank + 0x28);
            for (int b = 0; b < bps->Num; ++b) {
                char* e = bps->Data + (size_t)b * 0x20;
                uint64_t cls = *(uint64_t*)e;
                if (!cls || (!modCat && *(uint64_t*)(e + 8))) continue;
                uint64_t found = 0, byKey = 0;
                for (int k = 0; k < eng->Num && !found; ++k) {
                    uint64_t inst = *(uint64_t*)(eng->Data + (size_t)k * 8);
                    if (!inst || *(int*)(inst + 0xAC) != key) continue;
                    if (Q((void*)(inst + 0x10)) == cls) found = inst; else if (!byKey) byKey = inst;
                }
                if (!found) found = byKey;            // la clase puede venir sustituida por Remap_Engrams
                if (found) { *(uint64_t*)(e + 8) = found; ++linked; }
                else if (!*(uint64_t*)(e + 8)) ++missing;
            }
        });
    }
    if (linked || missing) Log(L"  árbol: %d recompensas enlazadas con su engrama%s", linked, missing ? L" (algunas sin engrama)" : L"");
}
// ---------------- 1.11.1: PURE PvP — astillero y aeronaves (EnableAirships) ----------------
// 1.11 quitaba del rango 413 del árbol el astillero, la aeronave y el timón: el juego se cerraba al entrar en la partida (10-dic), justo
// después. Se descarta tocar el árbol. Ahora, con EnableAirships=False ([ServerSettings] de GameUserSettings.ini; False por defecto), la
// receta del astillero (DAL_PrimalItemStructure_ShipYard, que se fabrica en la herrería) pasa a pedir el inventario de un astillero: sin
// astillero no se puede fabricar ninguno, y sin astillero tampoco aeronaves (su receta ya pide el astillero). Se cambia solo el puntero
// del único elemento de la lista. Los engramas siguen en el árbol; lo ya construido en una partida existente no se toca.
static char* LoadObj(const wchar_t* path);
static void PvPMoveCannon(const wchar_t* when);
static bool gPvPActive = false;   // PURE PvP (3853879694) en ActiveMods
static int gAirships = -1;   // -1 = sin leer
static bool AirshipsEnabled() {
    if (gAirships < 0) {
        wchar_t dir[MAX_PATH]; ExeDir(dir);
        wchar_t ini[MAX_PATH]; swprintf_s(ini, L"%s\\..\\..\\Saved\\Config\\%s\\GameUserSettings.ini", dir, A->cfg);
        wchar_t v[16]; GetPrivateProfileStringW(L"ServerSettings", L"EnableAirships", L"False", v, 16, ini);
        gAirships = (_wcsicmp(v, L"True") == 0 || wcscmp(v, L"1") == 0) ? 1 : 0;
        Log(L"PURE PvP: EnableAirships=%s", gAirships ? L"True (astillero y aeronaves como en el juego)" : L"False (no se pueden fabricar astilleros)");
    }
    return gAirships == 1;
}
typedef uint64_t (*TechInitFn)(void* gd, uint64_t a2, uint64_t a3, uint64_t a4);
static TechInitFn gTechInitOrig = nullptr;
static uint64_t HookTechInit(void* gd, uint64_t a2, uint64_t a3, uint64_t a4) {
    bool willBuild = false;
    __try {
        willBuild = Readable(gd, 0x3C70) && *((char*)gd + 0x3C68) == 0;
        if (willBuild) InjectModBranches();    // solo hace algo cuando los GameDataPlus ya se cargaron (dentro de LoadGameMods)
        if (willBuild) PvPMoveCannon(L"árbol");
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al añadir las ramas de los mods)"); }
    uint64_t r = gTechInitOrig(gd, a2, a3, a4);
    if (willBuild && gPlusMoved) {
        __try { LinkRewardEngrams(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al enlazar los engramas de las recompensas)"); }
    }
    return r;
}

// ---------------- 1.7: objetos del juego que se apilan (Community Fixes) ----------------
// UPrimalItem::MaxItemQuantity está en +0x73C (igual en el DevKit, el juego y el servidor: GetMaxItemQuantity y CanStackWithItem).
// Se cambia en el objeto por defecto de la clase original tras cargar los mods: así se apilan también las que ya tienen los jugadores.
// Solo si el valor es el original esperado.
static bool gCFActive = false;
// 1.8: PURE PvP (Workshop 3853879694). Es un mod aparte de Community Fixes: comparte con él solo las mejoras de las torres
// elementales (luces, encendido por zonas) y, si están los dos, manda PURE PvP en el apilado.
struct StackFix { const wchar_t* path; int was, want, wantPvP; };   // wantPvP: valor con PURE PvP (el del encargo)
static const StackFix kStackFixes[] = {
    { L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Items/Structure/arrangement/DAL_PrimalItemStructure_ElementTower_SmallAuto.Default__DAL_PrimalItemStructure_ElementTower_SmallAuto_C", 1, 100, 10 },
    { L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Items/Structure/arrangement/DAL_PrimalItemStructure_ElementStove.Default__DAL_PrimalItemStructure_ElementStove_C", 3, 100, 3 },
};
static bool gStacksDone = false;
static void PatchItemStacks() {
    if (gStacksDone || !(gCFActive || gPvPActive)) return;
    gStacksDone = true;
    StaticLoadObjectFn load = (StaticLoadObjectFn)(gBase + A->staticLoadObject); void* objCls = UObjectClass();
    for (const StackFix& f : kStackFixes) {
        const wchar_t* nm = wcsrchr(f.path, L'.') + 1;
        char* cdo = (char*)load(objCls, nullptr, f.path, nullptr, 0, nullptr, true);
        int* q = cdo ? (int*)(cdo + 0x73C) : nullptr;
        if (!q || !Readable(q, 4)) { Log(L"apilado: %s no se pudo cargar", nm); continue; }
        int want = gPvPActive ? f.wantPvP : f.want;
        if (want == *q) Log(L"apilado: %s se queda en %d%s", nm, want, gPvPActive ? L" (PURE PvP)" : L"");
        else if (*q == f.was || *q == f.want || *q == f.wantPvP) { int b = *q; *q = want; Log(L"apilado: %s %d -> %d%s", nm, b, want, gPvPActive ? L" (PURE PvP)" : L""); }
        else Log(L"apilado: %s tiene %d (se esperaba %d): no se toca", nm, *q, f.was);
    }
}

// Community Fixes (1.7): rendimiento de las torres elementales. Cada efecto de elemento (DAL_Special_ElementalTower_<elemento>)
// tiene un emisor con ParticleModuleLight (ParticleModuleLight_1, en todos los LOD): cada partícula es una luz dinámica
// (5 por segundo, unas 7 vivas por elemento y 2 elementos por torre: ~14 luces por torre a menos de 100 m). Con muchas torres
// son cientos de luces y baja mucho el FPS. Se pone SpawnFraction (float, +0x34 en UParticleModuleLight, igual en juego y
// servidor; registro de la propiedad en 0x20F33A9 del juego) a 0: el efecto se sigue viendo igual, pero sin luces dinámicas.
// Solo cambia algo en el cliente (el servidor no dibuja partículas). Se lee en cada aparición de partícula: vale al momento.
static const float kTowerLightFraction = 0.0f;
static bool gTowerLightsDone = false;
static void PatchTowerLights() {
    if (gTowerLightsDone || !(gCFActive || gPvPActive) || A != &kGame) return;
    gTowerLightsDone = true;
    static const wchar_t* kEl[] = { L"Wind", L"Fire", L"Earth", L"Water", L"Dark", L"Light" };
    StaticLoadObjectFn load = (StaticLoadObjectFn)(gBase + A->staticLoadObject); void* objCls = UObjectClass();
    int done = 0;
    for (const wchar_t* el : kEl) {
        wchar_t sys[300], path[340];
        swprintf(sys, 300, L"/Game/Mods/DarkAndLight/effect/Particles/Particles_Fight/DAL_Special_ElementalTower/DAL_Special_ElementalTower_%s.DAL_Special_ElementalTower_%s", el, el);
        if (!load(objCls, nullptr, sys, nullptr, 0, nullptr, true)) { Log(L"luces de torre: %s no se pudo cargar", el); continue; }
        swprintf(path, 340, L"%s.ParticleModuleLight_1", sys);
        char* mod = (char*)load(objCls, nullptr, path, nullptr, 0, nullptr, true);
        if (!mod) { swprintf(path, 340, L"%s:ParticleModuleLight_1", sys); mod = (char*)load(objCls, nullptr, path, nullptr, 0, nullptr, true); }
        float* f = mod ? (float*)(mod + 0x34) : nullptr;
        if (!f || !Readable(f, 4)) { Log(L"luces de torre: %s sin módulo de luz", el); continue; }
        if (*f == 1.0f) { *f = kTowerLightFraction; done++; }
        else Log(L"luces de torre: %s tiene %.3f (se esperaba 1): no se toca", el, *f);
    }
    Log(L"luces de torre: %d de 6 efectos sin luces dinámicas", done);
}

// ---------------- 1.8: PURE PvP — Magic Ammo Hub y Spell Generator ----------------
// El encargo pide que se puedan recoger como la Spell Tower (con bolsa de botín con lo que tengan dentro) y que salgan cerrados
// (solo la casa; siguen admitiendo código PIN). Se cambian los objetos por defecto de sus clases, en el juego y en el servidor:
//   APrimalStructure::PickupGivesItem (clase del objeto que da al recogerla; la torre la trae puesta y por eso se recoge),
//   APrimalStructureItemContainer::bDropInventoryOnDestruction (bolsa con el inventario al quitarla) y bIsLocked (cerrada).
// Los desplazamientos se leen de la reflexión del propio ejecutable (objetos UProperty «/Script/DNL.Clase:Propiedad»): el de
// PickupGivesItem se comprueba con la torre (debe contener ya la clase de su objeto) y los bits con bSupportsPinLocking, que el
// Generador y el Hub traen a 1. Si algo no cuadra no se toca nada.
static bool gPvPStationsDone = false;
static int gPropOffPos = -1;
static int gSidOff = -1;   // 1.26: StructureID
static int gPickOff = -1, gConsumeOff = -1, gDropB = -1; static unsigned char gDropM = 0;   // fase 3
static void* gContainerClass = nullptr; static void* gStructClass = nullptr; static void* gTowerClass = nullptr;   // posición de Offset_Internal dentro de un UProperty
static char* LoadObj(const wchar_t* path) {
    StaticLoadObjectFn load = (StaticLoadObjectFn)(gBase + A->staticLoadObject);
    return (char*)load(UObjectClass(), nullptr, path, nullptr, 0, nullptr, true);
}
static char* (*gGLoad)(const wchar_t*) = &LoadObj;   // las pruebas ponen aquí objetos falsos
static char* FindProp(const wchar_t* cls, const wchar_t* prop) {
    wchar_t path[200];
    swprintf_s(path, L"/Script/DNL.%s:%s", cls, prop); char* p = LoadObj(path);
    if (!p) { swprintf_s(path, L"/Script/DNL.%s.%s", cls, prop); p = LoadObj(path); }
    return p && Readable(p, 0x100) ? p : nullptr;
}
// Byte y máscara de un bool de bits: UBoolProperty guarda FieldSize, ByteOffset, ByteMask y FieldMask tras los campos de UProperty.
static int gBoolInfoPos = -1;   // posición de FieldSize en UBoolProperty: la misma en todos los bools (si no, no se toca)
static bool BoolBit(const wchar_t* cls, const wchar_t* prop, int& byteOff, unsigned char& mask) {
    char* p = FindProp(cls, prop); if (!p || gPropOffPos < 0) return false;
    int base = *(int*)(p + gPropOffPos);
    for (int i = gPropOffPos + 4; i + 4 <= 0x100; ++i) {
        unsigned char fs = p[i], bo = p[i + 1], bm = p[i + 2], fm = p[i + 3];
        if (fs == 1 && bo < 8 && bm && bm == fm && (bm & (bm - 1)) == 0) {
            if (gBoolInfoPos < 0) gBoolInfoPos = i; else if (gBoolInfoPos != i) return false;
            byteOff = base + bo; mask = bm; return true;
        }
    }
    return false;
}
// 1.11: el Heavy Cannon (DAL_PrimalItemStructure_ShipYard_Cannon) solo se fabrica en el astillero (CraftingRequiresInventoryComponent =
// [PrimalInventoryBP_Shipyard]). Con PURE PvP pasa a la herrería y a la herrería del castillo, las mismas estaciones que el pico de metal
// (PrimalInventoryBP_AnvilBench y DAL_PrimalInventoryBP_Human_tj). Lista nueva con GMalloc; la antigua no se libera.
// 1.11.2: en la 1.11.1 las recetas cambiaban (el astillero dejó de fabricarse), pero la lista del WorkBench seguía como antes (Ship Yard
// sí, Heavy Cannon no): esa lista se arma antes de LoadGameMods. Ahora se cambian también en el gancho del árbol (antes de que el juego
// lo arme) y se repite al acabar LoadGameMods; cada parte se hace una sola vez. La receta está en +0x760 (UPrimalItem, igual en 2018 y
// 2019); solo se cambia si contiene exactamente lo esperado.
static bool gCannonDone = false, gYardDone = false;
// 1.11.3: la 1.11 y la 1.11.2 cerraban el juego al entrar en la partida; lo común a las dos era llamar a StaticLoadObject dentro del
// gancho del árbol (en mitad de la carga). En el árbol solo se BUSCA (StaticFindObject: juego 0xE9CB70, servidor 0xEE6EA0; con el aviso
// «Illegal call to StaticFindObject() while serializing object data!»), sin cargar nada; si algo no está cargado aún, se deja para
// después de LoadGameMods, donde StaticLoadObject sí es seguro.
typedef void* (*StaticFindObjectFn)(void* cls, void* outer, const wchar_t* name, bool exact);
static char* FindObj(const wchar_t* path) {
    DWORD rva = (A == &kGame) ? 0xE9CB70 : 0xEE6EA0;
    static int ok = -1;
    if (ok < 0) { unsigned char w[16]; int n = HexToBytes("488bc455574883ec58", w); ok = memcmp(gBase + rva, w, n) == 0 ? 1 : 0;
                  if (!ok) Log(L"StaticFindObject no es el esperado: no se usa"); }
    if (!ok) return nullptr;
    return (char*)((StaticFindObjectFn)(gBase + rva))(nullptr, nullptr, path, false);
}
// 1.15: cambiar la receta no bastaba para que el Heavy Cannon saliera en el WorkBench (pruebas del autor, 12 y 13-dic). Leído en la memoria
// de la partida (13-dic): cada estación crea sus planos desde una lista fija de su plantilla, DefaultInventoryItems (+0x258), con la marca
// «es un plano» en DefaultEngrams (+0x2D0, un byte por entrada). La del WorkBench tiene 301 entradas, con el Ship Yard y sin el Heavy Cannon;
// la del astillero sí lo tiene. El jugador ve los planos de la estación que ya ha aprendido. Se añade el cañón al final de esa lista (juego y
// servidor: los planos los crea quien manda). Sin PURE PvP se quita y vuelven las recetas originales.
static char *gYardCls = nullptr, *gAnvilCls = nullptr, *gCastleCls = nullptr, *gCannonCls = nullptr, *gShipCls = nullptr;
// 1 = ya estaba bien, 2 = cambiada, 0 = no es ninguna de las dos recetas esperadas
static int SyncRecipe(char* item, bool cannon) {
    RawArray* arr = (RawArray*)(item + 0x760);
    if (!Readable(arr, 16) || arr->Num < 1 || arr->Num > 2 || !Readable(arr->Data, (size_t)arr->Num * 8)) return 0;
    char** d = (char**)arr->Data;
    if (!cannon) {
        char* want = gPvPActive && !AirshipsEnabled() ? gYardCls : gAnvilCls;
        if (arr->Num != 1 || (d[0] != gAnvilCls && d[0] != gYardCls)) return 0;
        if (d[0] == want) return 1;
        d[0] = want; return 2;
    }
    const bool isOld = arr->Num == 1 && d[0] == gYardCls, isNew = arr->Num == 2 && d[0] == gAnvilCls && d[1] == gCastleCls;
    if (!isOld && !isNew) return 0;
    if (gPvPActive == isNew) return 1;
    if (!gPvPActive) { d[0] = gYardCls; arr->Num = 1; return 2; }
    void* gmalloc = (void*)Q(gBase + A->gMalloc);
    ReallocFn realloc_ = gmalloc ? (ReallocFn)(*(void***)gmalloc)[0x20 / 8] : nullptr;
    char** block = realloc_ ? (char**)realloc_(gmalloc, nullptr, 2 * sizeof(char*), 0) : nullptr;
    if (!block) return 0;
    block[0] = gAnvilCls; block[1] = gCastleCls;   // la lista antigua no se libera
    arr->Data = (decltype(arr->Data))block; arr->Max = 2; arr->Num = 2; return 2;
}
// Pone o quita 'cls' al final de la lista de planos de una estación. 0 = la lista no es la esperada, 1 = ya estaba bien, 2 = cambiada
static int SyncStationList(char* tmpl, char* cls, bool on, int itemsOff, int flagsOff) {
    RawArray* items = (RawArray*)(tmpl + itemsOff); RawArray* flags = (RawArray*)(tmpl + flagsOff);
    if (!Readable(items, 16) || !Readable(flags, 16) || items->Num < 50 || items->Num > 2000 || items->Num != flags->Num ||
        !Readable(items->Data, (size_t)items->Num * 8) || !Readable(flags->Data, flags->Num)) return 0;
    char** d = (char**)items->Data; const int n = items->Num; int at = -1;
    for (int i = 0; i < n; ++i) { if (d[i] == cls) at = i; if ((unsigned char)flags->Data[i] > 1) return 0; }
    if ((at >= 0) == on) return 1;
    if (!on) { if (at != n - 1) return 0; items->Num = n - 1; flags->Num = n - 1; return 2; }
    void* gmalloc = (void*)Q(gBase + A->gMalloc);
    ReallocFn realloc_ = gmalloc ? (ReallocFn)(*(void***)gmalloc)[0x20 / 8] : nullptr;
    if (!realloc_) return 0;
    char** nd = (char**)realloc_(gmalloc, nullptr, (size_t)(n + 1) * 8, 0); char* nf = (char*)realloc_(gmalloc, nullptr, (size_t)n + 1, 0);
    if (!nd || !nf) return 0;
    memcpy(nd, d, (size_t)n * 8); nd[n] = cls; memcpy(nf, flags->Data, n); nf[n] = 1;   // las listas antiguas no se liberan
    items->Data = (decltype(items->Data))nd; items->Max = n + 1; items->Num = n + 1;
    flags->Data = (decltype(flags->Data))nf; flags->Max = n + 1; flags->Num = n + 1;
    return 2;
}
static void SyncWorkBench(const wchar_t* when, bool early) {
    static int itemsOff = -1, flagsOff = -1;
    if (itemsOff < 0) {
        if (early || gPropOffPos < 0) return;   // los desplazamientos se leen una vez, tras LoadGameMods
        char* a = FindProp(L"PrimalInventoryComponent", L"DefaultInventoryItems"); char* b = FindProp(L"PrimalInventoryComponent", L"DefaultEngrams");
        int x = a ? *(int*)(a + gPropOffPos) : 0, y = b ? *(int*)(b + gPropOffPos) : 0;
        if (x < 0x100 || x > 0x800 || y < 0x100 || y > 0x800) { Log(L"WorkBench: no se encontró su lista de planos (%X, %X): no se toca", x, y); return; }
        itemsOff = x; flagsOff = y;
    }
    if (!gCannonCls) return;
    const wchar_t* path = L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Structure/Arrangement/LiftEQU/DAL_StorageBox_AnvilBench.DAL_StorageBox_AnvilBench_C:PrimalInventoryBP_AnvilBench_C_0";
    char* tmpl = early ? FindObj(path) : LoadObj(path);
    if (!tmpl) { Log(L"WorkBench (%s): plantilla %s", when, early ? L"aún sin cargar, se deja para después" : L"NO encontrada"); return; }
    if (!gAnvilCls || !Readable(tmpl + 0x10, 8) || *(char**)(tmpl + 0x10) != gAnvilCls) { Log(L"WorkBench (%s): la plantilla no es la esperada: no se toca", when); return; }
    int r = SyncStationList(tmpl, gCannonCls, gPvPActive, itemsOff, flagsOff);
    if (r == 0) Log(L"WorkBench (%s): su lista de planos no es la esperada: no se toca", when);
    else if (r == 2) Log(L"WorkBench (%s): Heavy Cannon %s su lista de planos (%d entradas; +0x%X, +0x%X)", when, gPvPActive ? L"añadido a" : L"quitado de",
        ((RawArray*)(tmpl + itemsOff))->Num, itemsOff, flagsOff);
}
static void PvPMoveCannon(const wchar_t* when) {
    const bool early = wcsncmp(when, L"tras", 4) != 0;   // solo tras LoadGameMods se puede cargar; antes, solo buscar
    if (!gPvPActive && !gCannonDone && !gYardDone) return;   // nunca se cambió nada
    auto Get = [&](const wchar_t* path) { return early ? FindObj(path) : LoadObj(path); };
    char* yard = Get(L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Inventories/PrimalInventoryBP_Shipyard.PrimalInventoryBP_Shipyard_C");
    char* anvil = Get(L"/Game/PrimalEarth/CoreBlueprints/Inventories/PrimalInventoryBP_AnvilBench.PrimalInventoryBP_AnvilBench_C");
    char* castle = Get(L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Inventories/Castle/DAL_PrimalInventoryBP_Human_tj.DAL_PrimalInventoryBP_Human_tj_C");
    if (!yard || !anvil || !castle) { Log(L"PURE PvP (%s): recetas: estaciones aún sin cargar, se deja para después", when); return; }
    gYardCls = yard; gAnvilCls = anvil; gCastleCls = castle;
    char* cannon = Get(L"/Game/Mods/DarkAndLight/object/structure/Tower_Goblin/cannon/DAL_PrimalItemStructure_ShipYard_Cannon.Default__DAL_PrimalItemStructure_ShipYard_Cannon_C");
    if (!cannon) Log(L"PURE PvP (%s): Heavy Cannon aún sin cargar, se deja para después", when);
    else {
        int r = SyncRecipe(cannon, true);
        if (!r) Log(L"PURE PvP (%s): Heavy Cannon: la receta no es la esperada: no se toca", when);
        else {
            gCannonCls = *(char**)(cannon + 0x10); gCannonDone = gPvPActive;
            if (r == 2) Log(L"PURE PvP (%s): Heavy Cannon %s", when, gPvPActive ? L"se fabrica en el WorkBench y en la Castle Smithy" : L"vuelve a fabricarse solo en el astillero");
        }
    }
    SyncWorkBench(when, early);
    char* ship = Get(L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Structure/ShipYard/DAL_PrimalItemStructure_ShipYard.Default__DAL_PrimalItemStructure_ShipYard_C");
    if (!ship) Log(L"PURE PvP (%s): astillero aún sin cargar, se deja para después", when);
    else {
        int r = SyncRecipe(ship, false); const bool blocked = gPvPActive && !AirshipsEnabled();
        if (!r) Log(L"PURE PvP (%s): astillero: la receta no es la esperada: no se toca", when);
        else {
            gShipCls = *(char**)(ship + 0x10); gYardDone = blocked;
            if (r == 2) Log(L"PURE PvP (%s): el astillero %s", when, blocked ? L"solo se fabrica dentro de otro astillero" : L"vuelve a fabricarse en el WorkBench");
        }
    }
}
static void PvPSettingRaw(const wchar_t* key, const wchar_t* def, wchar_t* out, int max) {
    wchar_t dir[MAX_PATH]; ExeDir(dir);
    wchar_t ini[MAX_PATH]; swprintf_s(ini, L"%s\\..\\..\\Saved\\Config\\%s\\Game.ini", dir, A->cfg);
    GetPrivateProfileStringW(L"/script/dnl.shootergamemode", key, L"\x1", out, max, ini);
    if (out[0] != 1) return;
    swprintf_s(ini, L"%s\\..\\..\\Saved\\Config\\%s\\GameUserSettings.ini", dir, A->cfg);
    GetPrivateProfileStringW(L"ServerSettings", key, def, out, max, ini);
}
// 1.18: el probador escribió PvPDinoDecay y DisableStructurePlacementCollision sin la «b» y el ajuste no hacía nada. Ahora se acepta la
// clave tal cual y, si no está, la otra forma (con o sin la «b» inicial).
static void PvPSetting(const wchar_t* key, const wchar_t* def, wchar_t* out, int max) {
    PvPSettingRaw(key, L"\x2", out, max);
    if (out[0] != 2) return;
    wchar_t alt[128];
    if (key[0] == L'b' && iswupper(key[1])) wcscpy_s(alt, key + 1); else swprintf_s(alt, L"b%s", key);
    PvPSettingRaw(alt, def, out, max);
}
static bool PvPBool(const wchar_t* key, bool def) {
    wchar_t v[16]; PvPSetting(key, def ? L"True" : L"False", v, 16);
    return _wcsicmp(v, L"True") == 0 || wcscmp(v, L"1") == 0;
}
// 1.12.1: bAllowPlatformSaddleMultiFloors. En la 1.12 se forzaba bPreventPlatformSaddleMultiFloors (juego 0x373E27/0x373F01) y la
// aeronave seguía dejando dos pisos (prueba del autor, 11-dic): ese bloqueo nativo no actúa ahí; se deja como estaba. El autor decide
// limitar por altura: al colocar una pieza sobre una plataforma, el juego compara la altura de la pieza respecto a la montura con
// APrimalDinoCharacter::MaxSaddleStructuresHeight (juego +0x1AC0, servidor +0x1B80; aeronave 2000) en juego 0x36E532 / servidor 0x3D24D2:
// «movd xmm0, [rax+X]; mov eax,-0x13; cvtdq2ps xmm0,xmm0; comiss xmm1,xmm0» (rax = montura, xmm1 = altura). Ese movd pasa a un puente
// que llama a PlatformHeight(montura, altura, límite original) y usa lo que devuelve. Con bAllowPlatformSaddleMultiFloors=False el límite
// es PlatformSaddleFloorHeight (ajuste propio; 0 = sin cambio). 1.12.1 anota las alturas en el registro para medir un piso.
static unsigned char* AllocNear(unsigned char* target, size_t size);
static bool ObjName(void* obj, wchar_t* out, int max);
// 1.16: dos pisos en una criatura no los impide bPreventPlatformSaddleMultiFloors (ninguna criatura la lleva puesta y su valor de serie es 0),
// sino la altura máxima de serie (600; la aeronave 2000). Por eso bAllowPlatformSaddleMultiFloors=True no hacía nada: ahora sube el límite a
// kMultiFloorHeight. La aeronave queda como en el juego (petición del cliente, 14-dic): PlatformSaddleFloorHeight pasa a 0 por defecto; con 760
// vuelve a limitarse a un piso.
static const int kMultiFloorHeight = 2000;
static int gFloorLimit = 0; static bool gAllowFloors = false; static volatile LONG gFloorLogs = 0;
// 1.13: OverrideStructurePlatformPrevention (PDF: False). Con False, las torretas y pinchos no se pueden poner sobre una montura con
// plataforma: en el mismo puente llega en r9 la estructura que se coloca (r13 del juego, comprobado en 0x36E54D / servidor 0x3D24ED,
// «test byte [r13+bAllowAttachToSaddle], 2»). Torretas y pinchos se reconocen por el nombre de la clase. El límite pasa a -1000000.
static bool gOverridePlatform = false; static void* gTurretCls = nullptr; static bool gTurretIs = false; static volatile LONG gTurretLogs = 0;
static bool IsTurretOrSpike(char* st) {
    void* c = nullptr; __try { c = st ? *(void**)(st + 0x10) : nullptr; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    if (!c) return false;
    if (c == gTurretCls) return gTurretIs;
    wchar_t nm[160] = L""; bool r = false;
    __try { if (ObjName(c, nm, 160)) r = wcsstr(nm, L"ElementTower") || wcsstr(nm, L"Spike") || wcsstr(nm, L"PikeWall") || wcsstr(nm, L"Turret"); }
    __except (EXCEPTION_EXECUTE_HANDLER) { r = false; }
    gTurretCls = c; gTurretIs = r; return r;
}
static int PlatformHeight(char* dino, float z, int orig, char* st) {
    int lim = orig;
    if (gPvPActive && gAllowFloors && orig < kMultiFloorHeight) lim = kMultiFloorHeight;
    if (gPvPActive && !gAllowFloors && gFloorLimit > 0 && gFloorLimit < orig) lim = gFloorLimit;
    if (gPvPActive && !gOverridePlatform && IsTurretOrSpike(st)) {
        if (InterlockedIncrement(&gTurretLogs) <= 20) Log(L"plataforma: torreta o pinchos sobre una montura: no se puede (OverrideStructurePlatformPrevention=False)");
        return -1000000;
    }
    // 1.12.2: la comprobación corre en cada fotograma mientras se mueve la pieza fantasma; solo se anota cuando la altura cambia 25 o más.
    static float last = -1e9f;
    if (fabsf(z - last) >= 25.f && InterlockedIncrement(&gFloorLogs) <= 400) {
        last = z;
        wchar_t nm[96] = L"?"; __try { void* c = dino ? *(void**)(dino + 0x10) : nullptr; if (c) ObjName(c, nm, 96); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        Log(L"plataforma: pieza a %.0f de altura en %s (límite %d -> %d)%s", z, nm, orig, lim, z >= (float)lim ? L" NO SE PUEDE" : L"");
    }
    return lim;
}
static void PatchPlatformFloors() {
    // 1.16: los ajustes se leen en LoadOwnRules y se aplican en SetRules.  1.12.3: medido en la aeronave (11-dic, 1.12.2): pieza fantasma sobre la cubierta 589, techo del primer piso 664, pared del segundo
    // piso 847, techo del segundo 1047 (alturas respecto a la montura). 760 deja el primer piso con su techo y no el segundo.
    const bool game = (A == &kGame);
    unsigned char* site = (unsigned char*)gBase + (game ? 0x36E532 : 0x3D24D2);
    const int off = game ? 0x1AC0 : 0x1B80;
    unsigned char want[16] = { 0x66, 0x0F, 0x6E, 0x80, 0, 0, 0, 0, 0xB8, 0xED, 0xFF, 0xFF, 0xFF, 0x0F, 0x5B, 0xC0 };
    memcpy(want + 4, &off, 4);
    if (memcmp(site, want, 16) != 0) { Log(L"pisos en plataformas: el código no es el esperado: no se toca"); return; }
    unsigned char* t = AllocNear(site, 160); if (!t || llabs((long long)(t - (site + 5))) > 0x7FFF0000LL) return;
    unsigned char c[] = {
        0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,             // push rax rcx rdx r8 r9 r10 r11
        0x4C, 0x8B, 0xDC, 0x48, 0x83, 0xE4, 0xF0, 0x48, 0x81, 0xEC, 0x90, 0, 0, 0,   // mov r11,rsp; and rsp,-16; sub rsp,0x90
        0x4C, 0x89, 0x9C, 0x24, 0x80, 0, 0, 0,                                       // mov [rsp+0x80], r11
        0xF3, 0x0F, 0x7F, 0x4C, 0x24, 0x20, 0xF3, 0x0F, 0x7F, 0x54, 0x24, 0x30,      // movdqu [rsp+20],xmm1; [rsp+30],xmm2
        0xF3, 0x0F, 0x7F, 0x5C, 0x24, 0x40, 0xF3, 0x0F, 0x7F, 0x64, 0x24, 0x50,      // [rsp+40],xmm3; [rsp+50],xmm4
        0xF3, 0x0F, 0x7F, 0x6C, 0x24, 0x60,                                          // [rsp+60],xmm5
        0x48, 0x8B, 0xC8, 0x44, 0x8B, 0x80, 0, 0, 0, 0,                              // mov rcx,rax; mov r8d,[rax+off]
        0x4D, 0x8B, 0xCD,                                                            // mov r9, r13 (estructura)
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0,                              // mov rax, PlatformHeight; call rax
        0x66, 0x0F, 0x6E, 0xC0,                                                      // movd xmm0, eax
        0xF3, 0x0F, 0x6F, 0x4C, 0x24, 0x20, 0xF3, 0x0F, 0x6F, 0x54, 0x24, 0x30,      // restaurar xmm1..xmm5
        0xF3, 0x0F, 0x6F, 0x5C, 0x24, 0x40, 0xF3, 0x0F, 0x6F, 0x64, 0x24, 0x50,
        0xF3, 0x0F, 0x6F, 0x6C, 0x24, 0x60,
        0x48, 0x8B, 0xA4, 0x24, 0x80, 0, 0, 0,                                       // mov rsp,[rsp+0x80]
        0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59, 0x58,             // pop r11 r10 r9 r8 rdx rcx rax
        0xE9, 0, 0, 0, 0 };                                                          // jmp site+8
    size_t pR8 = 0; for (size_t k = 0; k + 3 < sizeof c; ++k) if (c[k] == 0x44 && c[k+1] == 0x8B && c[k+2] == 0x80) { pR8 = k + 3; break; }
    memcpy(c + pR8, &off, 4);
    size_t pFn = 0; for (size_t k = 0; k + 1 < sizeof c; ++k) if (c[k] == 0x48 && c[k+1] == 0xB8) { pFn = k + 2; break; }
    void* fn = (void*)&PlatformHeight; memcpy(c + pFn, &fn, 8);
    int32_t back = (int32_t)((site + 8) - (t + sizeof c)); memcpy(c + sizeof c - 4, &back, 4);
    memcpy(t, c, sizeof c);
    unsigned char j5[8] = { 0xE9, 0, 0, 0, 0, 0x0F, 0x1F, 0x00 };
    int32_t rel = (int32_t)(t - (site + 5)); memcpy(j5 + 1, &rel, 4);
    if (!WriteCode(site, j5, 8)) return;
    Log(L"plataformas: gancho de altura, torretas y pinchos puesto");
}
static void PvPReadOffsets() {
    if (gPropOffPos < 0) return;
    if (char* p = LoadObj(L"/Script/Engine.Pawn:PlayerState")) if (Readable(p, 0x100)) gPawnPSOff = *(int*)(p + gPropOffPos);
    if (char* p = FindProp(L"ShooterPlayerState", L"CurrentLoginTime")) gLoginOff = *(int*)(p + gPropOffPos);
    // 1.19: RETIRADO a petición de los probadores (se abusaba de la invulnerabilidad al conectarse): PreventOfflinePvPConnectionInvincibleInterval
    // ya no se lee y la protección queda en 0.
    gLoginProtect = 0;
    Log(L"conexión: protección %.0f s tras conectarse (PreventOfflinePvPConnectionInvincibleInterval); Pawn.PlayerState +0x%X, CurrentLoginTime +0x%X",
        gLoginProtect, gPawnPSOff, gLoginOff);
}
static void PatchPvPStations() {
    if (gPvPStationsDone) PvPMoveCannon(L"tras cargar los mods");   // 1.15: otra partida en la misma sesión
    if (gPvPStationsDone || !gPvPActive) return;
    gPvPStationsDone = true;
    const wchar_t* towerCdo = L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Structure/Arrangement/magicTower/ElementTower/DAL_ElementTower_SmallAuto.Default__DAL_ElementTower_SmallAuto_C";
    const wchar_t* towerItem = L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Items/Structure/arrangement/DAL_PrimalItemStructure_ElementTower_SmallAuto.DAL_PrimalItemStructure_ElementTower_SmallAuto_C";
    struct Station { const wchar_t* name; const wchar_t* cdo; const wchar_t* item; };
    static const Station kSt[] = {
        { L"Spell Generator", L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Structure/Arrangement/magicTower/ElementStove/DAL_ElementStove.Default__DAL_ElementStove_C",
          L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Items/Structure/arrangement/DAL_PrimalItemStructure_ElementStove.DAL_PrimalItemStructure_ElementStove_C" },
        { L"Magic Ammo Hub", L"/Game/TheShard/CoreBlueprints/Structure/Works/MagicCenter/DAL_MagicCenter.Default__DAL_MagicCenter_C",
          L"/Game/TheShard/CoreBlueprints/Structure/Works/MagicCenter/DAL_PrimalItemStructure_MagicCenter.DAL_PrimalItemStructure_MagicCenter_C" },
    };
    // 1) Desplazamiento de PickupGivesItem: posición de Offset_Internal en el UProperty, comprobada con la torre.
    char* pgi = FindProp(L"PrimalStructure", L"PickupGivesItem");
    char* tCdo = LoadObj(towerCdo); char* tItem = LoadObj(towerItem);
    if (!pgi || !tCdo || !tItem) { Log(L"PURE PvP: Hub/Generador: no se encontró PickupGivesItem o la torre: no se toca"); return; }
    int pickOff = -1;
    for (int i = 0x30; i <= 0x90; i += 4) {
        int v = *(int*)(pgi + i);
        if (v >= 0x400 && v < 0x2000 && Readable(tCdo + v, 8) && Q(tCdo + v) == (uint64_t)tItem) { gPropOffPos = i; pickOff = v; break; }
    }
    if (pickOff < 0) { Log(L"PURE PvP: Hub/Generador: PickupGivesItem no se pudo comprobar con la torre: no se toca"); return; }
    // 2) Bits, comprobados con bSupportsPinLocking (=1 en los dos).
    int pinB, dropB, lockB, supB = -1; unsigned char pinM, dropM, lockM, supM = 0;
    if (!BoolBit(L"PrimalStructureItemContainer", L"bSupportsPinLocking", pinB, pinM) ||
        !BoolBit(L"PrimalStructureItemContainer", L"bDropInventoryOnDestruction", dropB, dropM) ||
        !BoolBit(L"PrimalStructureItemContainer", L"bIsLocked", lockB, lockM)) { Log(L"PURE PvP: Hub/Generador: bits no encontrados: no se toca"); return; }
    gDropB = dropB; gDropM = dropM;
    // 1.14: sin bSupportsLocking el menú no ofrece «Lock/Unlock» aunque bIsLocked esté puesto (GetMultiUseEntries del contenedor).
    if (!BoolBit(L"PrimalStructureItemContainer", L"bSupportsLocking", supB, supM)) { supB = -1; Log(L"PURE PvP: bSupportsLocking no encontrado"); }
    if (char* cpi = FindProp(L"PrimalStructure", L"ConsumesPrimalItem")) gConsumeOff = *(int*)(cpi + gPropOffPos);
    gContainerClass = LoadObj(L"/Script/DNL.PrimalStructureItemContainer");
    gStructClass = LoadObj(L"/Script/DNL.PrimalStructure");
    gTowerClass = LoadObj(L"/Script/DNL.PrimalStructure_ElementTower");   // 1.25: solo las Spell Tower se recogen siempre
    if (!gTowerClass) Log(L"recogida: no se encontró la clase de las Spell Tower: siguen la regla del tiempo");
    if (char* sid = FindProp(L"PrimalStructure", L"StructureID")) { const int o = *(int*)(sid + gPropOffPos); if (o > 0x100 && o < 0x2000) gSidOff = o; }
    Log(L"recogida: StructureID +0x%X", gSidOff);
    gPickOff = pickOff;   // al final: los ganchos de la fase 3 esperan a tenerlo todo
    Log(L"PURE PvP: ConsumesPrimalItem +0x%X; clase de contenedores %s", gConsumeOff, gContainerClass ? L"encontrada" : L"NO encontrada");
    Log(L"PURE PvP: PickupGivesItem +0x%X; bSupportsPinLocking +0x%X/%02X; bDropInventoryOnDestruction +0x%X/%02X; bIsLocked +0x%X/%02X",
        pickOff, pinB, pinM, dropB, dropM, lockB, lockM);
    for (const Station& st : kSt) {
        char* cdo = LoadObj(st.cdo); char* item = LoadObj(st.item);
        if (cdo) gStationCls[&st - kSt] = (void*)Q(cdo + 0x10);
        if (!cdo || !item || !Readable(cdo + pickOff, 8) || !Readable(cdo + lockB, 1) || !Readable(cdo + dropB, 1)) { Log(L"PURE PvP: %s no se pudo cargar", st.name); continue; }
        if (!(cdo[pinB] & pinM)) { Log(L"PURE PvP: %s sin bSupportsPinLocking: los bits no cuadran, no se toca", st.name); continue; }
        uint64_t old = Q(cdo + pickOff);
        if (old && old != (uint64_t)item) { Log(L"PURE PvP: %s ya da otro objeto al recogerlo: no se toca", st.name); continue; }
        *(uint64_t*)(cdo + pickOff) = (uint64_t)item;
        cdo[dropB] |= dropM; cdo[lockB] |= lockM;
        if (supB >= 0) { Log(L"PURE PvP: %s: bSupportsLocking +0x%X/%02X era %d, ahora 1", st.name, supB, supM, (cdo[supB] & supM) ? 1 : 0); cdo[supB] |= supM; }
        Log(L"PURE PvP: %s se puede recoger (bolsa con su inventario) y sale cerrado", st.name);
    }
    PvPMoveCannon(L"tras cargar los mods");
    PvPReadOffsets();
}

// ---------------- 1.9: PURE PvP fase 3 — recoger estructuras y estaciones, con espera tras recibir daño ----------------
// En el juego, APrimalStructure::GetMultiUseEntries (juego 0x37F0B0, servidor 0x3E39A0) solo pone «Pickup» (opción 203) si la pieza
// tiene PickupGivesItem (una clase de PrimalItem) y si la virtual +0x9A8 lo permite (juego 0x3878C0, servidor 0x3EBE70: equipo,
// dueño personal y permisos de rango). TryMultiUse (juego 0x3810E0, servidor 0x3E56F0) con la opción 203 da al jugador un objeto de
// PickupGivesItem y quita la pieza (con bolsa si el contenedor tiene bDropInventoryOnDestruction; así funcionan ya Hub y Generator).
// Lo que se añade (solo con PURE PvP): cualquier pieza de jugador (equipo >= 50000) que se construye con un objeto
// (ConsumesPrimalItem) y no tiene PickupGivesItem recibe ese objeto como PickupGivesItem (en la propia pieza, al abrir su menú o al
// usar la opción); los contenedores sueltan su inventario en una bolsa al recogerlos; y no se puede recoger una pieza que haya recibido
// daño en los últimos StructurePickupDamageCooldown segundos ([ServerSettings] de GameUserSettings.ini; 180 por defecto, 0 = sin
// espera). El daño se anota en AShooterGameMode::AdjustDamage. La espera se comprueba en el servidor (TryMultiUse) y, si el daño ocurrió
// en el mismo proceso (partida local), también se oculta la opción del menú.
// 1.9.1: el daño a estructuras NO pasa por AShooterGameMode::AdjustDamage (prueba del 10-dic: ningún daño anotado). Se anota en
// APrimalStructure::TakeDamage (entrada +0x618 de la tabla virtual, la de AActor::TakeDamage según su exec; juego 0x37A730, servidor
// 0x3DE770; la usan 57 tablas; la torre tiene una propia que acaba en ella), con el daño que devuelve (> 0 = daño real).
struct PickAddrs { DWORD gmue; const char* gmueHex; int gmueStolen; DWORD tmu, perm, takeDamage; };
static const PickAddrs kPickGame   = { 0x37F0B0, "488954241055415441564157488d6c24c1", 17, 0x3810E0, 0x3878C0, 0x37A730 };
static const PickAddrs kPickServer = { 0x3E39A0, "4889542410555641544157488d6c24c1", 16, 0x3E56F0, 0x3EBE70, 0x3DE770 };
static const int kPickupIndex = 203;
static ULONGLONG gPickupCooldownMs = 180000;
struct DmgSlot { void* actor; ULONGLONG t; uint32_t id; };
// 1.26: StructureID (número propio de cada pieza, replicado). Sirve para que servidor y jugador hablen de la misma pieza y para no confundir una
// pieza nueva con otra ya destruida que ocupaba la misma memoria.
static uint32_t StructId(void* s) { return s && gSidOff > 0 ? *(uint32_t*)((char*)s + gSidOff) : 0; }
static const int kDmgSlots = 16384;
static DmgSlot gDmg[kDmgSlots];
static volatile LONG gDmgLogged = 0;
static inline unsigned DmgHash(void* a) { return (unsigned)(((uint64_t)a >> 4) * 2654435761u) & (kDmgSlots - 1); }
static void RecordDamage(void* actor) {
    unsigned h = DmgHash(actor); ULONGLONG now = GetTickCount64(); int oldest = h; ULONGLONG ot = ~0ull; const uint32_t id = StructId(actor);
    for (int i = 0; i < 8; ++i) {
        DmgSlot& d = gDmg[(h + i) & (kDmgSlots - 1)];
        if (d.actor == actor || !d.actor) { d.actor = actor; d.t = now; d.id = id; return; }
        if (d.t < ot) { ot = d.t; oldest = (h + i) & (kDmgSlots - 1); }
    }
    gDmg[oldest].actor = actor; gDmg[oldest].t = now; gDmg[oldest].id = id;
}
static ULONGLONG LastDamageId(void* actor, uint32_t id) {   // no lee la pieza: puede estar ya destruida
    unsigned h = DmgHash(actor);
    for (int i = 0; i < 8; ++i) { DmgSlot& d = gDmg[(h + i) & (kDmgSlots - 1)]; if (d.actor == actor) return d.id == id ? d.t : 0; }
    return 0;
}
static ULONGLONG LastDamage(void* actor) { return LastDamageId(actor, StructId(actor)); }
static bool OnPickupCooldown(void* s, ULONGLONG* left = nullptr) {
    if (!gPickupCooldownMs) return false;
    ULONGLONG t = LastDamage(s); if (!t) return false;
    ULONGLONG el = GetTickCount64() - t;
    if (el >= gPickupCooldownMs) return false;
    if (left) *left = (gPickupCooldownMs - el) / 1000;
    return true;
}
static bool IsA(void* obj, void* cls) {
    uint64_t c = Q((char*)obj + 0x10);
    for (int i = 0; c && i < 64; ++i, c = Q((void*)(c + 0x30))) if ((void*)c == cls) return true;
    return false;
}
// 1.16: AlwaysAllowStructurePickup (True = siempre) y StructurePickupTimeAfterPlacement (segundos), con el significado de ARK: con True se
// puede recoger siempre y el tiempo no cuenta; con False, solo durante esos segundos desde que se colocó. Las piezas que el juego ya deja
// recoger (PickupGivesItem en su clase: torres, Hub, Generador) no dependen de esto. Edad de la pieza: hora del mundo (GetWorld, entrada
// +0xF0 de la tabla virtual; TimeSeconds en +0x9F8, igual en juego y servidor) menos OriginalCreationTime; es el mismo reloj (juego 0x3B30DF).
// En un cliente unido (Role != 3) solo se conoce la hora en que la pieza apareció en su equipo (CreationTime): sirve para el menú, y decide el
// servidor.
static bool gAlwaysPickup = true; static double gPickupWindow = 30.0;
// 1.25: la 1.21 ocultaba «Pickup» en los servidores con AlwaysAllowStructurePickup=False (informe del 21-dic): calculaba la edad en el equipo del
// jugador con OriginalCreationTime, y esa propiedad NO se replica (se registra sin CPF_Net): allí vale 0 y toda pieza parecía muy antigua. Se
// vuelve a la hora en que la pieza apareció en ese equipo (CreationTime). Para que la opción no vuelva a salir al recargar una base (alejarse
// y volver), si otras 3 piezas de la misma casa aparecieron a menos de medio segundo, se trata como cargada, no como recién colocada. Quien
// decide es siempre el servidor, con OriginalCreationTime.
// También en la 1.25: «siempre se puede recoger» solo vale para las Spell Tower. El Heavy Cannon y las estructuras de Enchanted Garden traen
// PickupGivesItem en su clase y se libraban de la regla del tiempo.
// 1.26 (informe del 22-dic): en el equipo del jugador la pieza «nace» cada vez que entra en su zona (alejarse y volver, teletransporte, volver a
// entrar al servidor), así que la opción salía sin servir y se quitaba en las piezas buenas. Ya no se adivina: el servidor manda a los jugadores de
// la casa el StructureID de cada pieza que se puede recoger y los segundos que le quedan (canal de las reglas, texto DNLPVPK), también al entrar, y
// avisa si deja de poderse (daño). El menú solo enseña «Pickup» en las piezas de esa lista. Con un servidor sin 1.26 sigue lo de la 1.25.
static bool gPickChannel = false;
struct PickId { uint32_t id; ULONGLONG until; };
static const int kPickIds = 16384;
static PickId gPickIds[kPickIds];
static void PickClear() { memset(gPickIds, 0, sizeof gPickIds); }
static void PickSet(uint32_t id, ULONGLONG until) {
    if (!id) return;
    unsigned h = (id * 2654435761u) & (kPickIds - 1); int free_ = -1; const ULONGLONG now = GetTickCount64();
    for (int i = 0; i < 32; ++i) {
        const int k = (h + i) & (kPickIds - 1); PickId& p = gPickIds[k];
        if (p.id == id) { p.until = until; return; }
        if (free_ < 0 && (!p.id || p.until <= now)) free_ = k;
        if (!p.id) break;
    }
    if (free_ >= 0 && until) { gPickIds[free_].id = id; gPickIds[free_].until = until; }
}
static bool PickHas(uint32_t id) {
    if (!id) return false;
    unsigned h = (id * 2654435761u) & (kPickIds - 1);
    for (int i = 0; i < 32; ++i) { PickId& p = gPickIds[(h + i) & (kPickIds - 1)]; if (p.id == id) return GetTickCount64() < p.until; if (!p.id) return false; }
    return false;
}
static const wchar_t kPickTag[] = L"DNLPVPK;";
static bool ParsePick(const wchar_t* t) {   // DNLPVPK;<1 = lista nueva>;id,segundos;id,segundos;...
    const size_t n = wcslen(kPickTag); if (wcsncmp(t, kPickTag, n) != 0) return false;
    t += n; if (*t != L'0' && *t != L'1') return false;
    if (*t == L'1') PickClear();
    gPickChannel = true; const ULONGLONG now = GetTickCount64();
    if (t[1] != L';') return true;
    for (t += 2; *t;) {
        wchar_t* e; const unsigned long id = wcstoul(t, &e, 10); if (e == t || *e != L',') break;
        const wchar_t* q = e + 1; const long sec = wcstol(q, &e, 10); if (e == q || *e != L';' || sec < 0 || sec > 86400) break;
        PickSet((uint32_t)id, sec ? now + (ULONGLONG)sec * 1000 : 0); t = e + 1;
    }
    return true;
}
struct AgeEntry { char* s; double born; bool loaded; };
static AgeEntry gAgeCache[256];
static RawArray* LevelActors(void* tower);
static bool LoadedWithBase(char* s, double born, int createdOff) {
    AgeEntry& c = gAgeCache[((uintptr_t)s >> 4) & 255];
    if (c.s == s && c.born == born) return c.loaded;
    int together = 0; const int team = *(int*)(s + A->teamOff);
    RawArray* acts = LevelActors(s);
    if (acts) for (int i = 0; i < acts->Num && together < 3; ++i) {
        char* a = ((char**)acts->Data)[i];
        if (!a || a == s || *(int*)(a + A->teamOff) != team || fabs(*(double*)(a + createdOff) - born) > 0.5) continue;
        if (gStructClass && IsA(a, gStructClass)) ++together;
    }
    c.s = s; c.born = born; c.loaded = together >= 3; return c.loaded;
}
static bool IsSpellTower(void* s) { return gTowerClass && IsA(s, gTowerClass); }
static bool PickupByAge(char* s) {
    if (gAlwaysPickup || IsSpellTower(s)) return true;
    if (gPickChannel && *(unsigned char*)(s + A->roleOff) != 3) return PickHas(StructId(s));   // 1.26: lo que dice el servidor
    const int d = (A == &kGame) ? 0 : 0xC0;
    char* w = ((char* (*)(void*))(*(void***)s)[0xF0 / 8])(s); if (!w || !Readable(w + 0x9F8, 8)) return false;
    const bool authority = *(unsigned char*)(s + A->roleOff) == 3;
    const double born = *(double*)(s + (authority ? 0x238 : 0x230) + d), age = *(double*)(w + 0x9F8) - born;
    if (!(age >= -2.0 && age <= gPickupWindow)) return false;
    return authority || !LoadedWithBase(s, born, 0x230 + d);
}
static void EnsurePickup(char* s) {
    if (!gPvPActive || gPickOff < 0 || gConsumeOff < 0 || !s) return;
    if (*(int*)(s + A->teamOff) < 50000) return;
    if (!PickupByAge(s)) return;
    if (Q(s + gPickOff)) return;
    uint64_t item = Q(s + gConsumeOff);
    if (item) *(uint64_t*)(s + gPickOff) = item;
}
typedef uint64_t (*SGmueFn)(void* self, void* pc, void* entries);
typedef bool (*SPermFn)(void* self, void* pc);
typedef bool (*STmuFn)(void* self, void* pc, int index);
static SGmueFn gSGmueOrig = nullptr; static SPermFn gSPermOrig = nullptr; static STmuFn gSTmuOrig = nullptr;
typedef float (*STakeDamageFn)(void* self, float dmg, void* ev, void* inst, void* causer);
static STakeDamageFn gSTakeDamageOrig = nullptr;
static volatile LONG gStructDmgLogs = 0;
static float HookStructTakeDamage(void* self, float dmg, void* ev, void* inst, void* causer) {
    float r = gSTakeDamageOrig(self, dmg, ev, inst, causer);
    if (gPvPActive && self && r > 0.f) {
        RecordDamage(self);
        if (InterlockedIncrement(&gStructDmgLogs) <= 20) Log(L"recogida: daño a estructura anotado (%.1f)", r);
    }
    return r;
}
static volatile LONG gPickLogs = 0;
// 1.16: la tecla E recogía la pieza al instante. Una pulsación corta usa la primera opción del menú que no lleve la marca 0x20 (juego
// 0x585CB0); el juego pone «[Hold for Options]» (opción 0xC8, oculta en la rueda) delante de Demolish, pero no delante de Pickup. Se añade la
// misma entrada delante de Pickup cuando sería la primera, y además la pulsación corta nunca envía la opción 203 (PatchShortPress).
static const int kHoldIndex = 0xC8;
static void AddHoldEntry(RawArray* e) {
    if (!e || !e->Data || e->Num <= 0 || e->Num > 200) return;
    int at = -1;
    for (int i = 0; i < e->Num; ++i) {
        char* x = e->Data + (size_t)i * 0x40;
        if (*(int*)(x + 0x18) == kPickupIndex) { at = i; break; }
        if (!(*(int*)(x + 0x20) & 0x20)) return;   // otra opción va antes: la E ya hace otra cosa
    }
    if (at < 0) return;
    void* gmalloc = (void*)Q(gBase + A->gMalloc); if (!gmalloc) return;
    typedef void* (*ReFn)(void*, void*, size_t, uint32_t); ReFn re = (ReFn)(*(void***)gmalloc)[0x20 / 8];
    static const wchar_t kHold[] = L"[Hold for Options]"; const int len = (int)(sizeof kHold / 2);
    wchar_t* txt = (wchar_t*)re(gmalloc, nullptr, sizeof kHold, 0); if (!txt) return;
    memcpy(txt, kHold, sizeof kHold);
    if (e->Num + 1 > e->Max) {
        char* b = (char*)re(gmalloc, e->Data, (size_t)(e->Num + 4) * 0x40, 0); if (!b) return;
        e->Data = b; e->Max = e->Num + 4;
    }
    char* x = e->Data + (size_t)at * 0x40;
    memmove(x + 0x40, x, (size_t)(e->Num - at) * 0x40); e->Num++;
    FStr* fs = (FStr*)(x + 8); fs->Data = txt; fs->Num = len; fs->Max = len;
    *(int*)(x + 0x18) = kHoldIndex; *(int*)(x + 0x1C) = -999; *(int*)(x + 0x20) = (*(int*)(x + 0x20) & ~2) | 1;
}
// ---------------- 1.25: Enchanted Garden (PURE PvP) — menú del Gardener ----------------
// La tecla E del Gardener era «coger todo»: el juego añade esa opción (100, función remota ServerTransferAllFromRemoteInventory) a los inventarios
// con bRemoteInventoryAllowAddItems = False. En el mod ya vale True (con una lista de objetos admitidos que no deja meter nada), así que la E
// abre el inventario como en cualquier cofre, y «Pull All Items» pasa a la rueda.
static const int kPullAllIndex = 0xCF40;
static bool ClassNameIs(void* obj, const wchar_t* want) { wchar_t nm[96]; void* c = obj ? (void*)Q((char*)obj + 0x10) : nullptr; return c && ObjName(c, nm, 96) && wcscmp(nm, want) == 0; }
static bool IsGardener(void* s) {
    static void* yes = nullptr; void* c = (void*)Q((char*)s + 0x10); if (!c) return false;
    if (c == yes) return true;
    if (!ClassNameIs(s, L"EG_Collector_BP_C")) return false;
    yes = c; return true;
}
static void AddPullAll(RawArray* e) {
    if (!e || e->Num < 0 || e->Num > 200) return;
    void* gmalloc = (void*)Q(gBase + A->gMalloc); if (!gmalloc) return;
    typedef void* (*ReFn)(void*, void*, size_t, uint32_t); ReFn re = (ReFn)(*(void***)gmalloc)[0x20 / 8];
    static const wchar_t kTxt[] = L"Pull All Items"; const int len = (int)(sizeof kTxt / 2);
    wchar_t* txt = (wchar_t*)re(gmalloc, nullptr, sizeof kTxt, 0); if (!txt) return;
    memcpy(txt, kTxt, sizeof kTxt);
    if (e->Num + 1 > e->Max) {
        char* b = (char*)re(gmalloc, e->Data, (size_t)(e->Num + 4) * 0x40, 0); if (!b) return;
        e->Data = b; e->Max = e->Num + 4;
    }
    char* x = e->Data + (size_t)e->Num * 0x40; memset(x, 0, 0x40);
    FStr* fs = (FStr*)(x + 8); fs->Data = txt; fs->Num = len; fs->Max = len;
    *(int*)(x + 0x18) = kPullAllIndex; *(int*)(x + 0x20) = 0x20;   // 0x20: la pulsación corta de la E no la usa
    e->Num++;
}
static void GardenPullAll(char* gardener, char* pc);
static uint64_t HookStructGmue(void* self, void* pc, void* entries) {
    __try { EnsurePickup((char*)self); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    uint64_t r = gSGmueOrig(self, pc, entries);
    __try { if (gPvPActive) { AddHoldEntry((RawArray*)entries); if (IsGardener(self)) AddPullAll((RawArray*)entries); } } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
static bool HookStructPerm(void* self, void* pc) {
    __try { if (gPvPActive && (OnPickupCooldown(self) || (gPickOff >= 0 && !PickupByAge((char*)self)))) return false; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return gSPermOrig(self, pc);
}
static bool HookStructTmu(void* self, void* pc, int index) {
    if (index == kPullAllIndex && gPvPActive) {
        __try { if (IsGardener(self)) { GardenPullAll((char*)self, (char*)pc); return true; } } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"jardín: error al coger todo"); }
    }
    if (index == kPickupIndex && gPvPActive) {
        __try {
            ULONGLONG left = 0;
            if (OnPickupCooldown(self, &left)) {
                if (InterlockedIncrement(&gPickLogs) <= 50) Log(L"recogida: bloqueada, la pieza recibió daño (faltan %llu s)", left);
                return false;
            }
            if (gPickOff >= 0 && !PickupByAge((char*)self)) {
                if (InterlockedIncrement(&gPickLogs) <= 50) Log(L"recogida: bloqueada, han pasado más de %.0f s desde que se colocó", gPickupWindow);
                return false;
            }
            EnsurePickup((char*)self);
            if (gContainerClass && gDropB >= 0 && IsA(self, gContainerClass)) ((char*)self)[gDropB] |= gDropM;
            if (InterlockedIncrement(&gPickLogs) <= 50) Log(L"recogida: pieza recogida");
        } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"recogida: error"); }
    }
    return gSTmuOrig(self, pc, index);
}
// Las dos llamadas a ServerMultiUse de la pulsación corta de E (juego 0x5861A7 y 0x5862D2; la rueda usa otro camino).
static bool CallWithStructure(DWORD site, DWORD fnRva, const unsigned char movR9[3], void* fn);
static uint64_t ShortPress(void* pc, void* obj, int index) {
    __try { if (gPvPActive && index == kPickupIndex && gStructClass && obj && IsA(obj, gStructClass)) return 0; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return ((uint64_t (*)(void*, void*, int))(gBase + 0x7838E0))(pc, obj, index);
}
static void PatchShortPress() {
    if (A != &kGame) return;
    const unsigned char nop3[3] = { 0x0F, 0x1F, 0x00 };
    bool a = CallWithStructure(0x5861A7, 0x7838E0, nop3, (void*)&ShortPress), b = CallWithStructure(0x5862D2, 0x7838E0, nop3, (void*)&ShortPress);
    Log(L"recogida: la tecla E ya no recoge piezas, solo la rueda: %s", a && b ? L"sí" : L"NO");
}
static bool PatchStructurePickup() {
    const PickAddrs* P = (A == &kGame) ? &kPickGame : &kPickServer;
    wchar_t dir[MAX_PATH]; ExeDir(dir);
    wchar_t ini[MAX_PATH]; swprintf_s(ini, L"%s\\..\\..\\Saved\\Config\\%s\\GameUserSettings.ini", dir, A->cfg);
    wchar_t v[32]; GetPrivateProfileStringW(L"ServerSettings", L"StructurePickupDamageCooldown", L"180", v, 32, ini);
    double sec = _wtof(v); if (sec < 0) sec = 0;
    gPickupCooldownMs = (ULONGLONG)(sec * 1000.0);
    bool a = PatchJump(P->gmue, P->gmueHex, (void*)&HookStructGmue, P->gmueStolen, (void**)&gSGmueOrig);
    bool b = PatchJump(P->perm, "48895c2408574883ec20488bda488bf9", (void*)&HookStructPerm, 16, (void**)&gSPermOrig);
    bool c = PatchJump(P->tmu, "448944241848894c2408555356574156", (void*)&HookStructTmu, 16, (void**)&gSTmuOrig);
    bool d = PatchJump(P->takeDamage, "4055565741554156488dac2460feffff", (void*)&HookStructTakeDamage, 16, (void**)&gSTakeDamageOrig);
    Log(L"recogida de estructuras: daño %s", d ? L"sí" : L"NO");
    Log(L"recogida de estructuras: menú %s, permiso %s, uso %s; espera tras daño %.0f s (StructurePickupDamageCooldown)",
        a ? L"sí" : L"NO", b ? L"sí" : L"NO", c ? L"sí" : L"NO", sec);
    return a && b && c && d;
}

// ---------------- 1.10: PURE PvP fase 4 — sin fusión de casas ----------------
// La fusión es una opción del menú radial de otro jugador: «Merge-Tribe Accept Invitation To House: %s», opción 0x355, que añade
// AShooterCharacter::GetMultiUseEntries (juego 0x4A5800, servidor 0x5114E0; entrada +0x220 de la tabla virtual) y ejecuta
// TryMultiUse (juego 0x4A7430, servidor 0x512C50; entrada +0x6E0; switch de 0x320 a 0x370). Con PURE PvP la opción se quita del menú
// y, en el servidor, TryMultiUse la rechaza. Aceptar la invitación normal (unirse sin fusionar) sigue igual.
struct MergeAddrs { DWORD gmue; const char* gmueHex; int gmueStolen; DWORD tmu; };
static const MergeAddrs kMergeGame   = { 0x4A5800, "488bc4488950105553488d68a84881ec48010000", 20, 0x4A7430 };
static const MergeAddrs kMergeServer = { 0x5114E0, "488bc44889501055488d68c84881ec30010000", 19, 0x512C50 };
static const int kMergeIndex = 0x355;
static SGmueFn gCGmueOrig = nullptr; static STmuFn gCTmuOrig = nullptr;
static uint64_t HookCharGmue(void* self, void* pc, void* entries) {
    uint64_t r = gCGmueOrig(self, pc, entries);
    if (gPvPActive) {
        __try {
            RawArray* e = (RawArray*)entries;
            if (e && e->Data && e->Num > 0) {
                for (int i = 0; i < e->Num; ) {
                    if (*(int*)(e->Data + (size_t)i * 0x40 + 0x18) == kMergeIndex) {
                        // Se quita la entrada (su texto se queda sin liberar: unos pocos bytes cada vez que se abre el menú con invitación).
                        memmove(e->Data + (size_t)i * 0x40, e->Data + (size_t)(i + 1) * 0x40, (size_t)(e->Num - i - 1) * 0x40);
                        e->Num--;
                    } else ++i;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return r;
}
static volatile LONG gMergeLogs = 0;
static bool HookCharTmu(void* self, void* pc, int index) {
    if (gPvPActive && index == kMergeIndex) {
        if (InterlockedIncrement(&gMergeLogs) <= 20) Log(L"casas: fusión rechazada (PURE PvP)");
        return false;
    }
    return gCTmuOrig(self, pc, index);
}
static bool PatchHouseMerge() {
    const MergeAddrs* M = (A == &kGame) ? &kMergeGame : &kMergeServer;
    bool a = PatchJump(M->gmue, M->gmueHex, (void*)&HookCharGmue, M->gmueStolen, (void**)&gCGmueOrig);
    bool b = PatchJump(M->tmu, "48895c24205556574154415541564157", (void*)&HookCharTmu, 16, (void**)&gCTmuOrig);
    Log(L"casas: fusión quitada del menú %s; rechazada al usarla %s", a ? L"sí" : L"NO", b ? L"sí" : L"NO");
    return a && b;
}

// 1.13: MaxNumberOfPlayersInTribe (PDF: 6 en Game.ini [/script/dnl.shootergamemode]; 0 = sin límite). AShooterPlayerState::AddToTribe
// (juego 0x5C5A00, servidor 0x62AD00; hallada por su puente execAddToTribe, juego 0xBE2010) recibe rcx = PlayerState, rdx = FTribeData
// de la casa nueva, r8b = bMergeTribe, r9b = bForce. La propia función ya rechaza si FTribeData+0xB8 (límite de la casa, 0 = ninguno) es
// <= número de miembros (TArray de ID en +0x28, Num en +0x30). El gancho hace lo mismo con el ajuste, salvo con bForce (órdenes de admin).
typedef uint64_t (*AddTribeFn)(void*, char*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
static AddTribeFn gAddTribeOrig = nullptr; static int gMaxTribe = 0; static volatile LONG gTribeLogs = 0;
static uint64_t HookAddToTribe(void* ps, char* tribe, uint64_t merge, uint64_t force, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    if (gPvPActive && gMaxTribe > 0 && !(force & 0xFF) && tribe) {
        int n = -1; __try { n = *(int*)(tribe + 0x30); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (n >= gMaxTribe) {
            if (InterlockedIncrement(&gTribeLogs) <= 50) Log(L"casas: ingreso rechazado, la casa ya tiene %d miembros (MaxNumberOfPlayersInTribe=%d)", n, gMaxTribe);
            return 0;
        }
    }
    return gAddTribeOrig(ps, tribe, merge, force, a5, a6, a7, a8);
}
static bool PatchTribeLimit() {
    wchar_t v[32]; PvPSetting(L"MaxNumberOfPlayersInTribe", L"0", v, 32); gMaxTribe = _wtoi(v);   // PDF: 0 = sin límite (recomienda 4, 6 o 10)
    const bool game = (A == &kGame);
    bool ok = game ? PatchJump(0x5C5A00, "40555356574156488dac2430ffffff", (void*)&HookAddToTribe, 15, (void**)&gAddTribeOrig)
                   : PatchJump(0x62AD00, "4053555657" "4881ecb8010000" "83b9a83a000000", (void*)&HookAddToTribe, 19, (void**)&gAddTribeOrig);
    Log(L"casas: límite de miembros %d (MaxNumberOfPlayersInTribe; 0 = sin límite), gancho %s", gMaxTribe, ok ? L"sí" : L"NO");
    return ok;
}

// ---------------- 1.13: resto de ajustes .ini de PURE PvP (valores por defecto = los del PDF) ----------------
// Ayudante: escribe bytes solo si los actuales son los esperados.
static bool PatchBytes(DWORD rva, const char* expHex, const void* bytes, size_t n, size_t at) {
    unsigned char w[32]; int k = HexToBytes(expHex, w); unsigned char* p = (unsigned char*)gBase + rva;
    if (memcmp(p, w, k) != 0) { Log(L"  bytes inesperados en %X: no se toca", rva); return false; }
    return WriteCode(p + at, bytes, n);
}
// Puente de 5 bytes: copia de «n» bytes originales con código delante; vuelve a rva+n. Devuelve false si no hay memoria cerca.
static bool Bridge(DWORD rva, const char* expHex, size_t n, const unsigned char* pre, size_t preN, const unsigned char* post = nullptr, size_t postN = 0) {
    unsigned char w[32]; int k = HexToBytes(expHex, w); unsigned char* site = (unsigned char*)gBase + rva;
    if (k < (int)n || memcmp(site, w, k) != 0) { Log(L"  bytes inesperados en %X: no se toca", rva); return false; }
    unsigned char* t = AllocNear(site, preN + n + postN + 16 > 64 ? preN + n + postN + 16 : 64); if (!t || llabs((long long)(t - (site + 5))) > 0x7FFF0000LL) return false;
    size_t o = 0; if (preN) memcpy(t, pre, preN); o += preN; memcpy(t + o, site, n); o += n;
    if (postN) { memcpy(t + o, post, postN); o += postN; }
    t[o] = 0xE9; int32_t back = (int32_t)((site + n) - (t + o + 5)); memcpy(t + o + 1, &back, 4);
    unsigned char j[16]; j[0] = 0xE9; int32_t rel = (int32_t)(t - (site + 5)); memcpy(j + 1, &rel, 4);
    for (size_t i = 5; i < n; ++i) j[i] = 0x90;
    return WriteCode(site, j, n);
}

// bPvPDinoDecay (PDF: True). Las dos comprobaciones del decaimiento de criaturas (juego 0x279D43 y 0x28B8F7, servidor 0x2E0673 y
// 0x2F238D) saltan si GameState.bServerPVE (+0x4EC / +0x5AC) es falso. Con True se anula ese salto (je de 6 bytes → nop): las criaturas
// de casas inactivas también se pierden en PvP, con el periodo y bDisableDinoDecayPvE del juego.
// 1.25: PvPDinoDecayPeriodMultiplier (petición del probador). La hora en que una criatura queda abandonada (juego 0x28C340, servidor 0x2F2B10) es
// «última vez cerca de su casa» (+0x1BE0 / +0x1CA0) + DecayPeriod de la criatura (+0x1BB4 / +0x1C74) × PvEDinoDecayPeriodMultiplier. En PvP
// se multiplica además por este ajuste (1 = igual que en PvE).
typedef double (*DinoDecayFn)(char*);
static DinoDecayFn gDinoDecayOrig = nullptr; static double gDinoDecayMul = 1.0; static volatile LONG gDinoDecayLogs = 0;
static double HookDinoDecayTime(char* dino) {
    double r = gDinoDecayOrig(dino);
    if (!gPvPActive) return r;
    __try {
        const bool g = (A == &kGame); const double last = *(double*)(dino + (g ? 0x1BE0 : 0x1CA0));
        if (InterlockedIncrement(&gDinoDecayLogs) == 1) Log(L"decaimiento de criaturas: periodo %.0f s x %.2f", r - last, gDinoDecayMul);
        return last + (r - last) * gDinoDecayMul;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
static void PatchDinoDecay() {
    bool on = PvPBool(L"bPvPDinoDecay", true);
    if (!on) { Log(L"decaimiento de criaturas en PvP: bPvPDinoDecay=False (como el juego)"); return; }
    const bool game = (A == &kGame); const unsigned char nop6[6] = { 0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00 };
    bool a = game ? PatchBytes(0x279D43, "80b8ec040000000f84", nop6, 6, 7) : PatchBytes(0x2E0673, "80b8ac050000000f84", nop6, 6, 7);
    bool b = game ? PatchBytes(0x28B8F7, "4038b8ec0400000f84", nop6, 6, 7) : PatchBytes(0x2F238D, "4038b8ac0500000f84", nop6, 6, 7);
    Log(L"decaimiento de criaturas en PvP: bPvPDinoDecay=True, %s", a && b ? L"activo" : L"NO aplicado");
    wchar_t v[32]; PvPSetting(L"PvPDinoDecayPeriodMultiplier", L"1.0", v, 32); gDinoDecayMul = _wtof(v);
    if (!(gDinoDecayMul > 0.0)) gDinoDecayMul = 1.0; if (gDinoDecayMul > 1000.0) gDinoDecayMul = 1000.0;
    bool c = gDinoDecayMul == 1.0 || PatchJump(game ? 0x28C340 : 0x2F2B10, "40534883ec20488b01488bd9ff90f0000000", (void*)&HookDinoDecayTime, 18, (void**)&gDinoDecayOrig);
    Log(L"decaimiento de criaturas en PvP: PvPDinoDecayPeriodMultiplier=%.2f%s", gDinoDecayMul, c ? L"" : L" (NO aplicado)");
}

// OnlyDecayUnsnappedCoreStructures (PDF: True, «acelera el decaimiento de cimientos y pilares sueltos»). La función que da la hora en
// que una estructura queda abandonada en PvP (juego 0x381050, servidor 0x3E5660: [+0x760] + multiplicador × periodo; la usa la opción
// de demoler de bPvPStructureDecay) se engancha: un cimiento o pilar sin nada enganchado ni encima (LinkedStructures, StructuresPlacedOnFloor,
// PrimarySnappedStructureChild/Parent vacíos) queda abandonado como mucho FastDecayInterval segundos (43200 = 12 h, como ARK) después.
typedef double (*DecayFn)(char*);
static DecayFn gDecayOrig = nullptr; static bool gFastDecay = true; static double gFastInterval = 43200.0; static volatile LONG gDecayLogs = 0;
static double HookDecayTime(char* st) {
    double r = gDecayOrig(st);
    if (!gPvPActive || !gFastDecay || !st) return r;
    __try {
        const int d = (A == &kGame) ? 0 : 0xC0;
        bool foundation = (*(unsigned char*)(st + 0x618 + d) & 0x80) != 0, pillar = false;
        if (!foundation) { wchar_t nm[160] = L""; void* c = *(void**)(st + 0x10); if (c && ObjName(c, nm, 160)) pillar = wcsstr(nm, L"Pillar") != nullptr; }
        if (!foundation && !pillar) return r;
        if (*(int*)(st + 0x7A8 + d + 8) != 0 || *(int*)(st + 0x7C8 + d + 8) != 0) return r;
        if (*(void**)(st + 0x800 + d) || *(void**)(st + 0x808 + d)) return r;
        double fast = *(double*)(st + 0x760 + d) + gFastInterval;
        if (fast < r) {
            if (InterlockedIncrement(&gDecayLogs) <= 20) Log(L"decaimiento: %s suelto, abandonado antes (%.0f s en vez de %.0f s)", foundation ? L"cimiento" : L"pilar", gFastInterval, r - *(double*)(st + 0x760 + d));
            return fast;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
static void PatchFastDecay() {
    // 1.19: RETIRADO a petición de los probadores (se podía abusar para derribar bases ajenas): ya no se lee el .ini y no se engancha nada.
    gFastDecay = false;
    if (!gFastDecay) { Log(L"cimientos sueltos: decaimiento rápido retirado en la 1.19 (como el juego; OnlyDecayUnsnappedCoreStructures se ignora)"); return; }
    wchar_t v[32]; PvPSetting(L"FastDecayInterval", L"43200", v, 32); gFastInterval = _wtof(v); if (gFastInterval <= 0) gFastInterval = 43200.0;
    bool ok = PatchJump((A == &kGame) ? 0x381050 : 0x3E5660, "40534883ec20488b01488bd9ff90f0000000", (void*)&HookDecayTime, 18, (void**)&gDecayOrig);
    Log(L"cimientos sueltos: OnlyDecayUnsnappedCoreStructures=True, abandonados a los %.0f s (FastDecayInterval), gancho %s", gFastInterval, ok ? L"sí" : L"NO");
}

// bDisableStructurePlacementCollision (PDF: False = como el juego). Con True se anulan las lecturas de bUsePlacementCollisionCheck.
// 1.16: en la 1.13 solo se tocaba una (juego 0x3779A2; en el servidor, 0x3DB805, se buscaba un byte más allá y nunca se aplicaba) y el aviso «Is Obstructed» seguía saliendo: lo da otra, en la
// comprobación general de colocación (juego 0x36C780, servidor 0x3D0536: «test al,4; je»; código -2). Se tocan las dos, y se pueden poner y
// quitar en caliente (SetCollisionCheck) porque el valor puede llegar del servidor.
static bool gCollisionSites = false;
static void PatchPlacementCollision() {
    const bool g = (A == &kGame); unsigned char w[8];
    HexToBytes(g ? "41f6867806000004" : "41f6863807000004", w);
    bool a = memcmp(gBase + (g ? 0x3779A2 : 0x3DB805), w, 8) == 0;
    HexToBytes(g ? "a8040f8455010000" : "a8040f8454010000", w);
    bool b = memcmp(gBase + (g ? 0x36C780 : 0x3D0536), w, 8) == 0;
    gCollisionSites = a && b;
    Log(L"colisión al colocar: sitios %s", gCollisionSites ? L"encontrados" : L"NO encontrados: no se toca");
}
static void SetCollisionCheck(bool check) {
    if (!gCollisionSites) return;
    const bool g = (A == &kGame); const unsigned char v = check ? 4 : 0;
    char* p[2] = { gBase + (g ? 0x3779A2 : 0x3DB805) + 7, gBase + (g ? 0x36C780 : 0x3D0536) + 1 };
    for (char* q : p) if (*(unsigned char*)q != v) RawWrite(q, &v, 1);
}

// EnemyStructureBuildDistanceMultiplier (petición del cliente, 14-dic; por defecto 2). El juego no deja colocar un cimiento o una puerta a
// menos de PrimalGameData.EnemyFoundationPreventionRadius (+0x1158; 5000 de serie, 50 m) de un cimiento enemigo («Too close to an enemy
// Foundation or Gate»). Se multiplica el radio al leerlo en las dos búsquedas de esa regla (la tercera lectura, juego 0x36ECEF, es de las
// Magicka Bases y no se toca). En PvP el juego solo mira cimientos y puertas; con el multiplicador > 1 también los pilares sin enganchar
// (en juego 0x36D3D3 la regla se salta para lo demás si GameState.bServerPVE es falso; r13 = pieza).
static float gEnemyMul = 1.f; static volatile LONG gPillarLogs = 0;
static bool PillarCounts(char* st) {
    if (!gPvPActive || gEnemyMul <= 1.f || !st) return false;
    static void* cls = nullptr; static bool is = false;
    __try {
        void* c = (void*)Q(st + 0x10); if (!c) return false;
        if (c != cls) { wchar_t nm[160] = L""; is = ObjName(c, nm, 160) && wcsstr(nm, L"Pillar"); cls = c; }
        if (is && InterlockedIncrement(&gPillarLogs) == 1) Log(L"distancia a enemigos: los pilares sueltos también la respetan");
        return is;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void PatchEnemyDistance() {
    const bool g = (A == &kGame);
    unsigned char mul[] = { 0x50, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xF3, 0x0F, 0x59, 0x00, 0x58 };   // push rax; mov rax,&gEnemyMul; mulss xmm0,[rax]; pop rax
    void* f = (void*)&gEnemyMul; memcpy(mul + 3, &f, 8);
    bool a = Bridge(g ? 0x36D441 : 0x3D13BC, "f30f108158110000", 8, nullptr, 0, mul, sizeof mul);
    bool b = Bridge(g ? 0x36D5B0 : 0x3D1520, "f30f108058110000", 8, nullptr, 0, mul, sizeof mul);
    // cmp (original); jne +0x19; mov rcx,r13; sub rsp,20h; mov rax,PillarCounts; call rax; add rsp,20h; test al,al; (je original)
    unsigned char pil[] = { 0x75, 0x19, 0x49, 0x8B, 0xCD, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20, 0x84, 0xC0 };
    void* fn = (void*)&PillarCounts; memcpy(pil + 11, &fn, 8);
    bool c = Bridge(g ? 0x36D3D3 : 0x3D1316, g ? "4438b0ec0400000f84" : "4438b0ac0500000f84", 7, nullptr, 0, pil, sizeof pil);
    Log(L"distancia a enemigos: radio %s, pilares %s", a && b ? L"sí" : L"NO", c ? L"sí" : L"NO");
}

// bForceCanRideFliers (PDF: True = como el juego). Con False, APrimalDinoCharacter::CanRide (juego 0x2663D0, servidor 0x2CBE00) dice
// que no a las criaturas voladoras (bIsFlyerDino: juego +0x7EF bit 0, servidor +0x8AF).
typedef uint64_t (*CanRideFn)(char*, void*, void*, void*, uint64_t, uint64_t);
static CanRideFn gCanRideOrig = nullptr; static volatile LONG gRideLogs = 0;
static uint64_t HookCanRide(char* dino, void* pawn, void* a3, void* a4, uint64_t a5, uint64_t a6) {
    uint64_t r = gCanRideOrig(dino, pawn, a3, a4, a5, a6);
    if (gPvPActive && (r & 0xFF)) {
        bool flyer = false; __try { flyer = (*(unsigned char*)(dino + ((A == &kGame) ? 0x7EF : 0x8AF)) & 1) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (flyer) { if (InterlockedIncrement(&gRideLogs) <= 20) Log(L"montar: criatura voladora rechazada (bForceCanRideFliers=False)"); return r & ~(uint64_t)0xFF; }
    }
    return r;
}
static void PatchRideFliers() {
    if (PvPBool(L"bForceCanRideFliers", true)) { Log(L"montar voladores: bForceCanRideFliers=True (como el juego)"); return; }
    bool ok = PatchJump((A == &kGame) ? 0x2663D0 : 0x2CBE00, "4055535741544157488dac24b0feffff", (void*)&HookCanRide, 16, (void**)&gCanRideOrig);
    Log(L"montar voladores: bForceCanRideFliers=False, gancho %s", ok ? L"sí" : L"NO");
}

// ClampItemSpoilingTimes (PDF: False = como el juego). Al crear o apilar un objeto, el juego alarga su caducidad con
// GlobalSpoilingTimeMultiplier (juego 0x30E2E0, 0x31B44E, 0x2F8679; servidor 0x372BA0, 0x3801CE, 0x35D7D9: «movss [reg+0x3F8], xmm0»
// con rax = objeto por defecto de la clase). Con True un puente deja antes el valor en minss(xmm0, SpoilingTime de la clase).
static void PatchSpoilClamp() {
    if (!PvPBool(L"ClampItemSpoilingTimes", false)) { Log(L"caducidad: ClampItemSpoilingTimes=False (como el juego)"); return; }
    const unsigned char pre[8] = { 0xF3, 0x0F, 0x5D, 0x80, 0xF8, 0x03, 0x00, 0x00 };   // minss xmm0, [rax+0x3F8]
    const bool game = (A == &kGame); int n = 0;
    struct S { DWORD rva; const char* hex; } g[3] = { { 0x30E2E0, "f30f1183f8030000" }, { 0x31B44E, "f30f1186f8030000" }, { 0x2F8679, "f30f1186f8030000" } },
                                             sv[3] = { { 0x372BA0, "f30f1183f8030000" }, { 0x3801CE, "f30f1186f8030000" }, { 0x35D7D9, "f30f1186f8030000" } };
    for (int i = 0; i < 3; ++i) { const S& x = game ? g[i] : sv[i]; if (Bridge(x.rva, x.hex, 8, pre, sizeof pre)) ++n; }
    Log(L"caducidad: ClampItemSpoilingTimes=True, %d de 3 puntos limitados a la caducidad de la clase", n);
}

// EnableExtraStructurePreventionVolumes (PDF: True, «impide construir en zonas clave del mapa»). Las zonas de no construcción de las
// mazmorras (Air Temple, Lava Cave, Ice Cave, FKD) llevan bOnlyPreventInPvE. La comprobación (juego 0x62EFD0, servidor la misma en
// 0x693700) solo pasa por «test al,1 (bOnlyPreventInPvE); jne saltar zona» cuando la partida NO es PvE. Con True los dos «je» que llevan
// a esa prueba (copia del cliente [+0x747] y GameState.bServerPVE) se redirigen a la prueba siguiente: en PvP esas zonas también cuentan.
// 1.14: el comedero de domar (DAL_FeedingTrough_BP_Tame) sí se puede poner en esas zonas, como en el juego: hace falta para domar a la
// criatura de Air Temple. Ya no se cambian los saltos: en la lectura de los indicadores de la zona («mov eax,[zona+0x480]», servidor
// +0x540) se borra bOnlyPreventInPvE solo mientras gZoneStrict = 1, y lo ponen las dos llamadas a la comprobación según la pieza que se
// coloca (rdi en la primera, r13 en la segunda; igual en el juego y en el servidor).
static volatile unsigned char gZoneStrict = 0; static bool gZoneBridge = false; static bool gExtraZones = true; static volatile LONG gZoneLogs = 0;
typedef uint64_t (*ZoneFn)(void*, void*, uint64_t);
static bool IsTamingTrough(char* st) {
    static void* cls = nullptr; static bool is = false;
    void* c = (void*)Q(st + 0x10); if (!c) return false;
    if (c != cls) { wchar_t nm[160] = L""; bool r = ObjName(c, nm, 160) && wcsstr(nm, L"FeedingTrough_BP_Tame"); cls = c; is = r; }
    return is;
}
static uint64_t ZoneCheck(void* world, void* loc, uint64_t b, char* st) {
    bool strict = gPvPActive && gExtraZones;
    __try { if (strict && st && IsTamingTrough(st)) { strict = false; if (InterlockedIncrement(&gZoneLogs) == 1) Log(L"zonas de no construcción: el comedero de domar se permite en las mazmorras"); } }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    gZoneStrict = strict ? 1 : 0;
    uint64_t r = ((ZoneFn)(gBase + ((A == &kGame) ? 0x62EFD0 : 0x6936B0)))(world, loc, b);
    gZoneStrict = 0;
    return r;
}
// Cambia el destino de un «call rel32» por un puente que pone la pieza en r9 (movR9 = 3 bytes) y salta a 'fn'.
static bool CallWithStructure(DWORD site, DWORD fnRva, const unsigned char movR9[3], void* fn) {
    unsigned char* c = (unsigned char*)gBase + site;
    if (c[0] != 0xE8 || c + 5 + *(int32_t*)(c + 1) != (unsigned char*)gBase + fnRva) { Log(L"  llamada inesperada en %X: no se toca", site); return false; }
    unsigned char* t = AllocNear(c, 32); if (!t || llabs((long long)(t - (c + 5))) > 0x7FFF0000LL) return false;
    memcpy(t, movR9, 3); t[3] = 0xFF; t[4] = 0x25; *(uint32_t*)(t + 5) = 0; *(uint64_t*)(t + 9) = (uint64_t)fn;
    int32_t rel = (int32_t)(t - (c + 5));
    return WriteCode(c + 1, &rel, 4);
}
static void PatchPreventionVolumes() {
    const bool game = (A == &kGame); const DWORD fn = game ? 0x62EFD0 : 0x6936B0;
    unsigned char post[] = { 0x52, 0x48, 0xBA, 0, 0, 0, 0, 0, 0, 0, 0, 0xF6, 0x02, 0x01, 0x5A, 0x74, 0x03, 0x83, 0xE0, 0xFE };
    // push rdx; mov rdx, &gZoneStrict; test byte [rdx],1; pop rdx; jz +3; and eax, ~1
    void* fl = (void*)&gZoneStrict; memcpy(post + 3, &fl, 8);
    const unsigned char r9rdi[3] = { 0x4C, 0x8B, 0xCF }, r9r13[3] = { 0x4D, 0x8B, 0xCD };
    bool a = Bridge(game ? 0x62F08B : 0x69376B, game ? "8b8180040000a804" : "8b8140050000a804", 6, nullptr, 0, post, sizeof post);
    bool b = a && CallWithStructure(game ? 0x368FD1 : 0x3CC8F1, fn, r9rdi, (void*)&ZoneCheck);
    bool c = a && CallWithStructure(game ? 0x36CAAA : 0x3D085F, fn, r9r13, (void*)&ZoneCheck);
    gZoneBridge = a;
    Log(L"zonas de no construcción: gancho de las zonas de mazmorra %s", a && b && c ? L"sí" : L"NO");
}


// ---------------- 1.17: PURE PvP — Bola de Neutra (DetentionSphere) y torres ----------------
// Mazmorras (AllowNeutraBolaInDungeons, False por defecto): la bola no captura ni suelta criaturas dentro de las zonas de no construcción de las
// mazmorras (las que llevan bOnlyPreventInPvE: Air Temple, Lava Cave, Ice Cave, FKD). Se usa la comprobación de zonas del juego dos veces
// (con y sin esas zonas, ver PatchPreventionVolumes): si solo la estricta lo rechaza, el punto está en una mazmorra.
//   Captura: AShooterCharacter::SavePetParam (juego 0x4B1810 / servidor 0x51D100) convierte el objetivo en criatura con un Cast (juego 0x4B1962 ->
//     0x135970 / servidor 0x51D252 -> 0x19AD30); si devolvemos nada, el juego responde con su error 2 y no captura.
//   Suelta: al impactar el proyectil (juego 0x5E6C60 / servidor 0x64AA80) llama a la función que coloca la criatura guardada en el objeto
//     (juego 0x5E6E83 -> 0x33FA50 / servidor 0x64ACA3 -> 0x3A4020; rcx objeto, rdx punto del impacto). Si devolvemos false se sigue el camino
//     del propio juego para «no se pudo soltar»: la criatura sigue dentro de la bola y el jugador recibe el aviso.
// Torres (TurretsIgnorePetrifiedCreatures, True por defecto): la criatura recién soltada queda petrificada (APrimalCharacter::bIsPetrifaction) e
//   inmune; la Spell Tower la seguía eligiendo como objetivo y gastaba munición. FindTarget de APrimalStructure_ElementTower pregunta a bIsIgnoreActor
//   (juego 0x429E45 -> 0x42A460 / servidor 0x494385 -> 0x4949A0) por cada candidato: si está petrificado, se le ignora.
// Lo deciden el servidor o la partida alojada; los ganchos solo actúan con PURE PvP activo.
typedef void* (*CastFn)(void*);
typedef bool (*ReleaseFn)(void*, float*, void*, void*, void*);
typedef bool (*IgnoreFn)(void*, void*);
static ReleaseFn gBolaReleaseOrig = nullptr; static IgnoreFn gTowerIgnoreOrig = nullptr;
static bool gBolaDungeons = false, gTowerPetrified = true; static int gPetrB = -1; static unsigned char gPetrM = 0; static volatile LONG gBolaLogs = 0;
static void* ActorWorld(void* actor) { void** vt = actor ? *(void***)actor : nullptr; return vt ? reinterpret_cast<void* (*)(void*)>(vt[0xF0 / 8])(actor) : nullptr; }
static bool InDungeon(void* actor, float* loc) {
    if (!gZoneBridge || !actor || !loc) return false;
    void* w = ActorWorld(actor); if (!w) return false;
    ZoneFn zf = (ZoneFn)(gBase + ((A == &kGame) ? 0x62EFD0 : 0x6936B0));
    // 1.25: las zonas de no construcción solo existen en los 4 mapas de mazmorra y todas llevan bOnlyPreventInPvE = False (comprobado en los
    // mapas), así que la segunda consulta («¿se permite sin ellas?») siempre decía que no y la Bola nunca se bloqueaba. Basta con la primera.
    gZoneStrict = 1; uint64_t strict = zf(w, loc, 0); gZoneStrict = 0;
    return (strict & 0xFF) == 0;
}
static float* ActorLoc(void* actor) {
    const bool game = (A == &kGame); char* root = (char*)Q((char*)actor + (game ? 0x258 : 0x318));
    float* l = root ? (float*)(root + (game ? 0x130 : 0x1F0)) : nullptr;
    return l && Readable(l, 12) ? l : nullptr;
}
typedef bool (*CanCaptureFn)(void*, void*);
static CanCaptureFn gBolaCanOrig = nullptr; static volatile LONG gBolaCalls = 0;
static bool HookBolaCanCapture(void* weapon, void* dino) {
    __try {
        if (dino && gPvPActive && !gBolaDungeons) {
            bool in = InDungeon(dino, ActorLoc(dino));
            if (InterlockedIncrement(&gBolaCalls) <= 5) Log(L"Bola de Neutra: intento de captura (%s)", in ? L"en mazmorra" : L"fuera de mazmorra");
            if (in) {
                if (InterlockedIncrement(&gBolaLogs) <= 20) Log(L"Bola de Neutra: captura rechazada dentro de una mazmorra");
                return false;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return gBolaCanOrig(weapon, dino);
}
static volatile LONG gBolaRelCalls = 0;
static bool HookBolaRelease(void* item, float* loc, void* a3, void* err, void* outLoc) {
    __try {
        if (gPvPActive && !gBolaDungeons) {
            void* owner = reinterpret_cast<void* (*)(void*)>(gBase + A->getOwner)(item);
            // 1.24: el punto del impacto o el propio jugador dentro de una mazmorra
            bool atHit = InDungeon(owner, loc), atOwner = owner ? InDungeon(owner, ActorLoc(owner)) : false;
            if (InterlockedIncrement(&gBolaRelCalls) <= 10)
                Log(L"Bola de Neutra: intento de suelta (impacto %s, jugador %s%s)", atHit ? L"en mazmorra" : L"fuera", atOwner ? L"en mazmorra" : L"fuera", owner ? L"" : L", sin dueño");
            if (atHit || atOwner) {
                if (InterlockedIncrement(&gBolaLogs) <= 20) Log(L"Bola de Neutra: suelta rechazada dentro de una mazmorra (la criatura sigue en la bola)");
                return false;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return gBolaReleaseOrig(item, loc, a3, err, outLoc);
}
// 1.24: en el servidor dedicado la captura NO pasa por la comprobación local de arriba (la hace el cliente, que luego manda las RPC
// ServerInitEffect y ServerSaveMonster de AShooterWeaponDetentionSphere). Se enganchan sus _Implementation en la tabla virtual de la clase
// (+0xB40 ServerInitEffect(dino): efecto; +0xB38 ServerSaveMonster(dino): guarda la criatura en la bola; mismas entradas en juego y servidor,
// servidor 0x666300 / 0x666B70). Si la criatura o el jugador están en una mazmorra no se hace nada: la criatura sigue libre.
typedef void (*BolaRpcFn)(void*, void*);
static BolaRpcFn gBolaSaveOrig = nullptr, gBolaInitOrig = nullptr; static volatile LONG gBolaSrvCalls = 0;
static bool BolaBlocked(void* weapon, void* dino, const wchar_t* what) {
    if (!weapon || !dino || !gPvPActive || gBolaDungeons) return false;
    void* pawn = (void*)Q((char*)weapon + ((A == &kGame) ? 0x7E0 : 0x8A0));
    bool d = InDungeon(dino, ActorLoc(dino)), p = pawn ? InDungeon(pawn, ActorLoc(pawn)) : false;
    if (InterlockedIncrement(&gBolaSrvCalls) <= 10) Log(L"Bola de Neutra: %s (criatura %s, jugador %s)", what, d ? L"en mazmorra" : L"fuera", p ? L"en mazmorra" : L"fuera");
    return d || p;
}
static void HookBolaSave(void* weapon, void* dino) {
    bool block = false;
    __try { block = BolaBlocked(weapon, dino, L"captura pedida al servidor"); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (block) { if (InterlockedIncrement(&gBolaLogs) <= 20) Log(L"Bola de Neutra: captura rechazada dentro de una mazmorra (servidor)"); return; }
    gBolaSaveOrig(weapon, dino);
}
static void HookBolaInit(void* weapon, void* dino) {
    bool block = false;
    __try { block = BolaBlocked(weapon, dino, L"efecto de captura pedido al servidor"); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (block) return;
    gBolaInitOrig(weapon, dino);
}
static bool gBolaSrvInit = false; static int PatchBolaVt(void** vt);
static void ResolveBolaServer() {
    if (gBolaSrvInit) return;
    gBolaSrvInit = true;
    char* o = LoadObj(L"/Script/DNL.Default__ShooterWeaponDetentionSphere"); void** vt = o ? *(void***)o : nullptr;
    int ok = PatchBolaVt(vt);
    Log(L"Bola de Neutra (servidor): ServerSaveMonster y ServerInitEffect enganchados %d de 2", ok);
}
static int PatchBolaVt(void** vt) {     // tabla de AShooterWeaponDetentionSphere: juego 0x2ED2940, servidor 0x2A775E0
    int ok = 0;
    struct { int off; void* hook; BolaRpcFn* orig; } e[2] = { { 0xB38, (void*)&HookBolaSave, &gBolaSaveOrig }, { 0xB40, (void*)&HookBolaInit, &gBolaInitOrig } };
    for (auto& x : e) {
        if (!vt || !Readable(vt + x.off / 8, 8)) break;
        unsigned char* f = (unsigned char*)vt[x.off / 8];
        // las dos empiezan con «test rdx, rdx; je» (no hacen nada sin criatura)
        if (f < (unsigned char*)gBase || f > (unsigned char*)gBase + 0x8000000 || !Readable(f, 5) || f[0] != 0x48 || f[1] != 0x85 || f[2] != 0xD2 || (f[3] != 0x74 && !(f[3] == 0x0F && f[4] == 0x84))) {
            Log(L"  Bola: entrada +%X inesperada, no se toca", x.off); continue;
        }
        *x.orig = (BolaRpcFn)f; void* h = x.hook;
        if (RawWrite(vt + x.off / 8, &h, 8)) ++ok;
    }
    return ok;
}
static bool HookTowerIgnore(void* tower, void* ch) {
    __try { if (ch && gPvPActive && gTowerPetrified && IsPetrified(ch)) return true; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return gTowerIgnoreOrig(tower, ch);
}
// Cambia el destino de un «call rel32» (comprobando el destino esperado) por 'hook', a través de un salto cercano; devuelve el destino original.
static bool RedirectCall(DWORD site, DWORD expect, void* hook, void** orig) {
    unsigned char* c = (unsigned char*)gBase + site;
    if (c[0] != 0xE8 || c + 5 + *(int32_t*)(c + 1) != (unsigned char*)gBase + expect) { Log(L"  llamada inesperada en %X: no se toca", site); return false; }
    unsigned char* t = AllocNear(c, 16); if (!t || llabs((long long)(t - (c + 5))) > 0x7FFF0000LL) return false;
    t[0] = 0xFF; t[1] = 0x25; *(uint32_t*)(t + 2) = 0; *(uint64_t*)(t + 6) = (uint64_t)hook;
    *orig = gBase + expect;
    int32_t rel = (int32_t)(t - (c + 5));
    return WriteCode(c + 1, &rel, 4);
}
// 1.25: la 1.19 enganchaba ServerPetrifactionActor en 3 tablas virtuales, pero está en 24 y las criaturas de Blueprint usan otras: casi nunca se
// anotaba. La marca real es un byte de APrimalCharacter (juego +0x1050, servidor +0x1110) que el juego pone a 1 al petrificar (juego 0x5DFD30,
// servidor 0x643EC0) y quita en ClientsToPetrifaction (servidor 0x288180) al terminar. La torre vuelve a buscar objetivo cada 2 ticks.
static bool IsPetrified(void* ch) {
    const unsigned char* p = (const unsigned char*)ch + ((A == &kGame) ? 0x1050 : 0x1110);
    if (!Readable(p, 1) || *p != 1) return false;
    if (InterlockedIncrement(&gBolaLogs) <= 40) Log(L"torres: criatura petrificada ignorada");
    return true;
}
static void ResolvePetrified() {}
static void PatchBola() {
    const bool game = (A == &kGame);
    gBolaDungeons = PvPBool(L"AllowNeutraBolaInDungeons", false);
    gTowerPetrified = PvPBool(L"TurretsIgnorePetrifiedCreatures", true);
    // 1.19: la 1.17 enganchaba SavePetParam (juego 0x4B1962 / servidor 0x51D252), que es de la ReviveRock (Dal_WeapReviveRock), no de la
    // Bola: por eso la captura en mazmorras seguía funcionando. La Bola es nativa (AShooterWeaponDetentionSphere): su disparo (juego 0x600xxx /
    // servidor 0x665390, entrada +0xA28) pregunta «¿se puede capturar?» (juego 0x6011C0 / servidor 0x6658A0: listas blanca +0xDF0 y negra +0xE00
    // en el servidor) y, si es que no, el juego cancela y avisa al jugador con su propio mensaje (0xD3).
    bool c = RedirectCall(game ? 0x600F12 : 0x6655F2, game ? 0x6011C0 : 0x6658A0, (void*)&HookBolaCanCapture, (void**)&gBolaCanOrig);
    bool r = RedirectCall(game ? 0x5E6E83 : 0x64ACA3, game ? 0x33FA50 : 0x3A4020, (void*)&HookBolaRelease, (void**)&gBolaReleaseOrig);
    bool t = RedirectCall(game ? 0x429E45 : 0x494385, game ? 0x42A460 : 0x4949A0, (void*)&HookTowerIgnore, (void**)&gTowerIgnoreOrig);
    Log(L"Bola de Neutra: captura %s, suelta %s (AllowNeutraBolaInDungeons=%s%s); torres e inmunes %s (TurretsIgnorePetrifiedCreatures=%s)",
        c ? L"enganchada" : L"NO", r ? L"enganchada" : L"NO", gBolaDungeons ? L"True" : L"False", gZoneBridge ? L"" : L", SIN zonas: no se bloquea",
        t ? L"enganchadas" : L"NO", gTowerPetrified ? L"True" : L"False");
}
static void PatchPvPSettings() {
    PatchPreventionVolumes();
    PatchDinoDecay();
    PatchFastDecay();
    PatchPlacementCollision();
    PatchEnemyDistance();
    PatchRideFliers();
    PatchSpoilClamp();
    wchar_t v[32]; PvPSetting(L"bClampHomeServerXP", L"False", v, 32);
    Log(L"bClampHomeServerXP=%s: sin efecto (Dark and Light no tiene clústeres de servidores)", v);
}

// ---------------- 1.16: reglas del servidor en los equipos de los jugadores ----------------
// Colocar una pieza lo comprueba primero el equipo del jugador (la pieza fantasma) y luego el servidor. Los dos leían su propio .ini: con un
// True en el servidor, el equipo del jugador seguía en False y la pieza salía en rojo (prueba del cliente en su servidor, 14-dic). Ahora el
// servidor envía sus valores a cada jugador y mandan mientras dura la conexión; al volver a una partida propia se recuperan los del .ini.
// Envío: APlayerController::ClientMessage (función de red del motor), cada vez que el jugador toma control de un personaje
// (ServerAcknowledgePossession, que también ocurre al entrar). Un jugador sin este cargador solo ve una línea en la consola.
struct PvPRules { int floors, floorHeight, turrets, noCollision, zones, always, window, airships; float enemy; float garden; };   // garden (1.27): FertilizerCraftingSpeed; 0 = el servidor no lo envía
static PvPRules gOwnRules; static bool gOwnLoaded = false, gServerRules = false;
static volatile float gGardenSpeed = 0.f;   // 1.27: la del servidor al que se está unido; 0 = sin cambio
static void PvPApplyAirships(int on) {
    if (gAirships == on) return;
    gAirships = on; if (gPvPActive) PvPMoveCannon(L"reglas del servidor");   // este texto no empieza por «tras»: solo busca, no carga
}
static void SetRules(const PvPRules& r, const wchar_t* why) {
    gAllowFloors = r.floors != 0; gFloorLimit = r.floorHeight; gOverridePlatform = r.turrets != 0; gExtraZones = r.zones != 0;
    gAlwaysPickup = r.always != 0; gPickupWindow = r.window; gEnemyMul = gPvPActive ? r.enemy : 1.f;
    SetCollisionCheck(!(gPvPActive && r.noCollision));
    PvPApplyAirships(r.airships ? 1 : 0);
    gGardenSpeed = gServerRules ? r.garden : 0.f;
    if (gServerRules && gPvPActive) Log(L"jardín: velocidad del servidor x%.2f", r.garden);
    if (gPvPActive) Log(L"reglas (%s): bAllowPlatformSaddleMultiFloors=%d PlatformSaddleFloorHeight=%d OverrideStructurePlatformPrevention=%d bDisableStructurePlacementCollision=%d "
        L"EnableExtraStructurePreventionVolumes=%d AlwaysAllowStructurePickup=%d StructurePickupTimeAfterPlacement=%d EnemyStructureBuildDistanceMultiplier=%.2f EnableAirships=%d",
        why, r.floors, r.floorHeight, r.turrets, r.noCollision, r.zones, r.always, r.window, r.enemy, r.airships);
}
static bool CleanRules(PvPRules& r) {   // nada de lo que llegue de fuera se usa sin acotar
    auto b = [](int& v) { v = v ? 1 : 0; }; b(r.floors); b(r.turrets); b(r.noCollision); b(r.zones); b(r.always); b(r.airships);
    if (r.floorHeight < 0 || r.floorHeight > 100000) r.floorHeight = 0;
    if (r.window < 0) r.window = 0; if (r.window > 86400) r.window = 86400;
    if (!(r.enemy > 0.f)) r.enemy = 1.f; if (r.enemy > 10.f) r.enemy = 10.f;
    if (!(r.garden >= 1.f)) r.garden = 0.f; if (r.garden > 10000.f) r.garden = 10000.f;
    return true;
}
static void LoadOwnRules() {
    if (gOwnLoaded) return;
    gOwnLoaded = true; PvPRules& r = gOwnRules; wchar_t v[32];
    r.floors = PvPBool(L"bAllowPlatformSaddleMultiFloors", false);
    PvPSetting(L"PlatformSaddleFloorHeight", L"0", v, 32); r.floorHeight = _wtoi(v);
    r.turrets = PvPBool(L"OverrideStructurePlatformPrevention", false);
    r.noCollision = PvPBool(L"bDisableStructurePlacementCollision", false);
    r.zones = PvPBool(L"EnableExtraStructurePreventionVolumes", true);
    r.always = PvPBool(L"AlwaysAllowStructurePickup", true);
    PvPSetting(L"StructurePickupTimeAfterPlacement", L"30", v, 32); r.window = (int)(_wtof(v) + 0.5);
    PvPSetting(L"EnemyStructureBuildDistanceMultiplier", L"2.0", v, 32); r.enemy = (float)_wtof(v);
    r.airships = AirshipsEnabled();
    wchar_t dir[MAX_PATH], ini[MAX_PATH]; ExeDir(dir); swprintf_s(ini, L"%s\\..\\..\\Saved\\Config\\%s\\GameUserSettings.ini", dir, A->cfg);
    GetPrivateProfileStringW(L"EnchantedGarden", L"FertilizerCraftingSpeed", L"1", v, 32, ini); r.garden = (float)_wtof(v);
    if (!(r.garden >= 1.f)) r.garden = 1.f;   // los mismos límites que pone el mod (1 a 10000)
    CleanRules(r);
}
static void UseOwnRules() { LoadOwnRules(); gServerRules = false; gPickChannel = false; PickClear(); SetRules(gOwnRules, L"propias"); }
static const wchar_t kRulesTag[] = L"DNLPVP1;";
static int FormatRules(const PvPRules& r, wchar_t* out, int max) {
    return swprintf_s(out, max, L"%s%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;", kRulesTag, r.floors, r.floorHeight, r.turrets, r.noCollision, r.zones, r.always, r.window,
        (int)(r.enemy * 100.f + 0.5f), r.airships, (int)(r.garden * 100.f + 0.5f));
}
static bool ParseRules(const wchar_t* t, PvPRules& r) {
    const size_t n = wcslen(kRulesTag); if (wcsncmp(t, kRulesTag, n) != 0) return false;
    int e = 0, g = 0;   // g: solo desde la 1.27 (los cargadores anteriores leen las 9 primeras igual)
    if (swscanf_s(t + n, L"%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;", &r.floors, &r.floorHeight, &r.turrets, &r.noCollision, &r.zones, &r.always, &r.window, &e, &r.airships, &g) < 9) return false;
    r.enemy = (float)e / 100.f; r.garden = (float)g / 100.f; return CleanRules(r);
}
typedef void (*ExecFn)(char* self, char* stack, void* result);
static ExecFn gAckOrig = nullptr, gMsgOrig = nullptr; static volatile LONG gRuleSends = 0;
static void SendClientText(char* pc, wchar_t* t) {
    FStr s; s.Data = t; s.Num = (int)wcslen(t) + 1; s.Max = s.Num;
    ((void (*)(void*, const FStr*, uint64_t, float))(gBase + ((A == &kGame) ? 0x1B39F00 : 0x19770C0)))(pc, &s, 0, 0.f);
}
static void (*gSendText)(char*, wchar_t*) = &SendClientText;   // las pruebas ponen aquí la suya
static void PickSendAll(char* pc);
static void HookAckPossession(char* pc, char* stack, void* result) {   // en quien manda (servidor o partida alojada)
    gAckOrig(pc, stack, result);
    __try {
        if (!gPvPActive || gServerRules || !pc || *(unsigned char*)(pc + A->roleOff) != 3) return;
        wchar_t t[128]; FormatRules(gOwnRules, t, 128); gSendText(pc, t);
        PickSendAll(pc);
        if (InterlockedIncrement(&gRuleSends) <= 20) Log(L"reglas enviadas a un jugador: %s", t);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"reglas: error al enviarlas"); }
}
static void HookClientMessage(char* pc, char* stack, void* result) {   // en el equipo del jugador
    bool mine = false;
    __try {
        // Llamada de red: sin código de Blueprint (+0x20) y con los parámetros en Locals (+0x28); el primero es el texto.
        if (pc && stack && !*(void**)(stack + 0x20)) {
            FStr* s = *(FStr**)(stack + 0x28); PvPRules r;
            if (s && s->Data && s->Num > 8 && s->Num < 2048 && s->Data[s->Num - 1] == 0 && wcsncmp(s->Data, L"DNLPVP", 6) == 0) {
                mine = true;
                if (*(unsigned char*)(pc + A->roleOff) != 3 && gPvPActive && ParsePick(s->Data)) {}
                else if (*(unsigned char*)(pc + A->roleOff) != 3 && gPvPActive && ParseRules(s->Data, r)) {
                    static PvPRules last; if (!gServerRules || memcmp(&last, &r, sizeof r) != 0) { gServerRules = true; last = r; SetRules(r, L"del servidor"); }
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"reglas: error al leer las del servidor"); }
    if (!mine) gMsgOrig(pc, stack, result);
}
// 1.26: en quien manda. Cada segundo mira las piezas nuevas (las últimas de la lista de actores; cada 10 s, todas) y envía a los jugadores de esa casa
// su StructureID y los segundos que le quedan. Las torres (se recogen siempre) no hacen falta en la lista.
struct PickPiece { char* s; uint32_t id; int team; ULONGLONG until; bool sent, dmg; };
static PickPiece gPickPieces[4096]; static int gPickN = 0; static volatile LONG gPickSendLogs = 0;
static RawArray* gMainActs = nullptr; static void* gMainWorld = nullptr;   // actores del nivel persistente (los que se crean en partida)
static void* gPcClass = nullptr;
struct PickMsg {
    wchar_t t[1000]; int n = 0, items = 0; char* pc; bool reset;
    PickMsg(char* p, bool r) : pc(p), reset(r) { Head(); }
    void Head() { n = swprintf_s(t, L"%s%d;", kPickTag, reset ? 1 : 0); items = 0; reset = false; }
    void Add(uint32_t id, int sec) { if (n > 970) Flush(); n += swprintf_s(t + n, 1000 - n, L"%u,%d;", id, sec); ++items; }
    void Flush() { gSendText(pc, t); Head(); }
};
static int PickLeft(const PickPiece& p) { const ULONGLONG now = GetTickCount64(); return p.dmg || p.until <= now ? 0 : (int)min((p.until - now) / 1000, 86400ull); }
static void PickSendAll(char* pc) {
    if (gAlwaysPickup || gSidOff <= 0) return;
    const int team = *(int*)(pc + A->teamOff); PickMsg m(pc, true);
    for (int i = 0; i < gPickN; ++i) if (gPickPieces[i].team == team && team >= 50000) { const int left = PickLeft(gPickPieces[i]); if (left > 0) m.Add(gPickPieces[i].id, left); }
    m.Flush();
}
static void PickScan(RawArray* acts, int from) {
    const ULONGLONG now = GetTickCount64();
    for (int i = acts->Num - 1; i >= from; --i) {
        char* a = ((char**)acts->Data)[i]; if (!a || (*(uint32_t*)(a + 8) & 0x20000000)) continue;
        const int team = *(int*)(a + A->teamOff); if (team < 50000 || !gStructClass) continue;
        if (*(double*)(a + 0x238 + ((A == &kGame) ? 0 : 0xC0)) <= 0.0 || !IsA(a, gStructClass) || IsSpellTower(a)) continue;
        const uint32_t id = StructId(a); if (!id || !PickupByAge(a)) continue;
        bool known = false; for (int k = gPickN - 1; k >= 0 && !known; --k) known = gPickPieces[k].id == id;
        if (known || gPickN >= 4096) continue;
        char* w = (char*)gMainWorld; const double left = gPickupWindow - (*(double*)(w + 0x9F8) - *(double*)(a + 0x238 + ((A == &kGame) ? 0 : 0xC0)));
        PickPiece& p = gPickPieces[gPickN++]; p.s = a; p.id = id; p.team = team; p.until = now + (ULONGLONG)(max(left, 0.0) * 1000.0); p.sent = false; p.dmg = false;
    }
}
static void PickPass() {
    if (gAlwaysPickup || gSidOff <= 0 || gPickOff < 0 || !gMainActs || !gMainWorld) return;
    static int round = 0; const bool all = (round++ % 10) == 0; const ULONGLONG now = GetTickCount64();
    int n = 0; for (int i = 0; i < gPickN; ++i) if (gPickPieces[i].until > now) gPickPieces[n++] = gPickPieces[i];
    gPickN = n;
    PickScan(gMainActs, all ? 0 : max(gMainActs->Num - 3000, 0));
    bool news = false;
    for (int i = 0; i < gPickN; ++i) {
        PickPiece& p = gPickPieces[i]; const ULONGLONG t = gPickupCooldownMs ? LastDamageId(p.s, p.id) : 0; const bool dmg = t && now - t < gPickupCooldownMs;
        if (dmg != p.dmg) { p.dmg = dmg; p.sent = false; } if (!p.sent) news = true;
    }
    if (!news) return;
    if (!gPcClass) gPcClass = gGLoad(L"/Script/DNL.ShooterPlayerController"); if (!gPcClass) return;
    static void* cls[2] = {}; int msgs = 0, items = 0;   // última clase que es / no es un jugador: evita recorrer la herencia de cada actor
    for (int i = 0; i < gMainActs->Num; ++i) {
        char* a = ((char**)gMainActs->Data)[i]; if (!a || (*(uint32_t*)(a + 8) & 0x20000000)) continue;
        const int team = *(int*)(a + A->teamOff); if (team < 50000) continue;
        void* c = *(void**)(a + 0x10); if (c == cls[1]) continue;
        if (c != cls[0]) { if (IsA(a, gPcClass)) cls[0] = c; else { cls[1] = c; continue; } }
        PickMsg m(a, false);
        for (int k = 0; k < gPickN; ++k) if (!gPickPieces[k].sent && gPickPieces[k].team == team) m.Add(gPickPieces[k].id, PickLeft(gPickPieces[k]));
        if (m.items) { items += m.items; ++msgs; m.Flush(); }
    }
    for (int k = 0; k < gPickN; ++k) gPickPieces[k].sent = true;
    if (msgs && InterlockedIncrement(&gPickSendLogs) <= 30) Log(L"recogida: %d avisos de piezas a %d jugadores (%d piezas en plazo)", items, msgs, gPickN);
}
static void PatchRuleSync() {
    const bool g = (A == &kGame); unsigned char w[24]; int n = HexToBytes("4c8bdc49895b084d894318574883ec4033c0488bf9", w);
    bool a = memcmp(gBase + (g ? 0x1B39F00 : 0x19770C0), w, n) == 0 &&
             PatchJump(g ? 0x1F06500 : 0x1D35190, "48895c24104889742418574883ec20488b4220", (void*)&HookAckPossession, 15, (void**)&gAckOrig);
    bool b = !g || PatchJump(0x1F0CC50, "48895c24185556574883ec30488b4220", (void*)&HookClientMessage, 16, (void**)&gMsgOrig);
    Log(L"reglas del servidor para los jugadores: envío %s, recepción %s", a ? L"sí" : L"NO", !g ? L"(no aplica)" : b ? L"sí" : L"NO");
}

// ---------------- Gancho de LoadGameMods ----------------
typedef uint64_t (*LoadModsFn)(void* self, uint64_t mods, uint64_t flag, uint64_t a4);
static LoadModsFn gOriginal = nullptr;

// ---------------- 1.17: PURE PvP — runa de forma de búho (AllowOwlShapeshift) ----------------
// Opción de servidor pedida por los administradores de PURE PvP para quitar la forma de búho. La runa (DAL_ShardItemConsumable_Rune_Shapeshift_Owl) no tiene código
// propio: al usarla, UPrimalItem da al personaje BuffToGiveOwnerCharacter (Buff_Shapeshift_Owl, que lo convierte) y gasta la runa
// (bConsumeItemOnUse). Con AllowOwlShapeshift=False se dejan los dos vacíos en el objeto por defecto: la runa se sigue fabricando, comprando y
// teniendo (la misión «Incarnation and Shapeshift» avanza al fabricarla o comprarla), pero usarla no convierte ni la gasta. Lo decide quien manda
// (servidor o partida alojada). Con True, o sin PURE PvP, se reponen los valores originales.
// 1.18: lo mismo para las otras dos runas de forma de TheShard (las pidió el probador como «Sandworm» y «Slaugh»): gusano y Lantern Priest.
struct RuneFix { const wchar_t* key; const wchar_t* name; const wchar_t* cdo; const wchar_t* buff; char* c; void* b; int bo, cb; unsigned char cm; bool off, bad; };
static RuneFix gRunes[3] = {
    { L"AllowOwlShapeshift", L"búho", L"/Game/TheShard/CoreBlueprints/Item/Consumable/DAL_ShardItemConsumable_Rune_Shapeshift_Owl.Default__DAL_ShardItemConsumable_Rune_Shapeshift_Owl_C",
      L"/Game/TheShard/CoreBlueprints/Buffs/Buff_Shapeshift_Owl.Buff_Shapeshift_Owl_C" },
    { L"AllowSandwormShapeshift", L"gusano (Sandworm)", L"/Game/TheShard/CoreBlueprints/Item/Consumable/DAL_ShardItemConsumable_Rune_Shapeshift_Worm.Default__DAL_ShardItemConsumable_Rune_Shapeshift_Worm_C",
      L"/Game/TheShard/CoreBlueprints/Buffs/Buff_Shapeshift_Worm.Buff_Shapeshift_Worm_C" },
    { L"AllowSlaughShapeshift", L"Lantern Priest (Slaugh)", L"/Game/TheShard/CoreBlueprints/Item/Consumable/DAL_ShardItemConsumable_Rune_Shapeshift_LanternPriest.Default__DAL_ShardItemConsumable_Rune_Shapeshift_LanternPriest_C",
      L"/Game/TheShard/CoreBlueprints/Buffs/Buff_Shapeshift_Lanternpriest.Buff_Shapeshift_Lanternpriest_C" },
};
static void PatchOwlRune() {
    for (RuneFix& r : gRunes) {
        if (r.bad) continue;
        if (!r.c) {
            if (!gPvPActive || gPropOffPos < 0) continue;
            char* cdo = LoadObj(r.cdo); char* buff = LoadObj(r.buff);
            char* bp = FindProp(L"PrimalItem", L"BuffToGiveOwnerCharacter"); int cb = -1; unsigned char cm = 0;
            if (!cdo || !buff || !bp || !BoolBit(L"PrimalItem", L"bConsumeItemOnUse", cb, cm)) { Log(L"runa %s: no se encontró (runa %p, buff %p)", r.name, cdo, buff); r.bad = true; continue; }
            int off = *(int*)(bp + gPropOffPos);
            if (off <= 0 || off > 0x2000 || !Readable(cdo + off, 8) || *(void**)(cdo + off) != buff || !(cdo[cb] & cm)) {
                Log(L"runa %s: valores inesperados (+0x%X), no se toca", r.name, off); r.bad = true; continue; }
            r.c = cdo; r.b = buff; r.bo = off; r.cb = cb; r.cm = cm;
        }
        bool off = gPvPActive && !PvPBool(r.key, true);
        if (off == r.off) { if (off) Log(L"runa %s: sigue desactivada", r.name); continue; }
        *(void**)(r.c + r.bo) = off ? nullptr : r.b;
        if (off) r.c[r.cb] &= ~r.cm; else r.c[r.cb] |= r.cm;
        r.off = off;
        Log(L"runa %s: %s (%s=%s)", r.name, off ? L"DESACTIVADA, se fabrica y se compra pero no convierte" : L"como en el juego", r.key, off ? L"False" : L"True");
    }
}
// 1.18 (PURE PvP): una Spell Tower no se puede colocar encima de otra (el probador las apilaba). APrimalStructure::PreventPlacingOnFloorClasses
// del objeto por defecto de las dos torres pasa a [DAL_ElementTower, DAL_ElementTower_SmallAuto] (estaba vacío). Lista nueva con GMalloc; sin
// PURE PvP se vuelve a dejar vacía (el bloque no se libera).
static const wchar_t* kTowerCls[2] = { L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Structure/Arrangement/magicTower/ElementTower/DAL_ElementTower.DAL_ElementTower_C",
    L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Structure/Arrangement/magicTower/ElementTower/DAL_ElementTower_SmallAuto.DAL_ElementTower_SmallAuto_C" };
static const wchar_t* kTowerDef[2] = { L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Structure/Arrangement/magicTower/ElementTower/DAL_ElementTower.Default__DAL_ElementTower_C",
    L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Structure/Arrangement/magicTower/ElementTower/DAL_ElementTower_SmallAuto.Default__DAL_ElementTower_SmallAuto_C" };
static char* gStackBlock = nullptr; static bool gStackOn = false, gStackBad = false; static RawArray* gStackArr[2] = {};
static void PatchTowerStacking() {
    if (gStackBad || gPvPActive == gStackOn) return;
    if (!gStackArr[0]) {
        if (!gPvPActive || gPropOffPos < 0) return;
        char* pr = FindProp(L"PrimalStructure", L"PreventPlacingOnFloorClasses"); int off = pr ? *(int*)(pr + gPropOffPos) : -1;
        char* cls[2] = { LoadObj(kTowerCls[0]), LoadObj(kTowerCls[1]) }; char* cdo[2] = { LoadObj(kTowerDef[0]), LoadObj(kTowerDef[1]) };
        void* gmalloc = (void*)Q(gBase + A->gMalloc); ReallocFn realloc_ = gmalloc ? (ReallocFn)(*(void***)gmalloc)[0x20 / 8] : nullptr;
        bool ok = off > 0 && off < 0x2000 && cls[0] && cls[1] && cdo[0] && cdo[1] && realloc_;
        for (int k = 0; ok && k < 2; ++k) { RawArray* a = (RawArray*)(cdo[k] + off); ok = Readable(a, 16) && a->Num == 0; gStackArr[k] = a; }
        if (ok) { gStackBlock = (char*)realloc_(gmalloc, nullptr, 16, 0); ok = gStackBlock != nullptr; }
        if (!ok) { Log(L"torres: no se pudo impedir apilarlas (+0x%X)", off); gStackBad = true; gStackArr[0] = nullptr; return; }
        ((char**)gStackBlock)[0] = cls[0]; ((char**)gStackBlock)[1] = cls[1];
    }
    for (RawArray* a : gStackArr) {
        if (gPvPActive) { a->Data = gStackBlock; a->Num = 2; a->Max = 2; } else { a->Data = nullptr; a->Num = 0; a->Max = 0; }
    }
    gStackOn = gPvPActive;
    Log(L"torres: %s", gStackOn ? L"no se pueden colocar encima de otra torre (PURE PvP)" : L"se pueden apilar como en el juego");
}
// 1.18 (PURE PvP, petición del probador): fabricación más rápida en forjas (Forge y Finery) y trituradoras (Mortar and Pestle normal y de
// nivel alto), por StationCraftingSpeedMultiplier (2.0 por defecto; 1.0 = como el juego).
// 1.19: en la 1.18 se cambiaba CraftingItemSpeed en el objeto por defecto del inventario, pero las piezas colocadas copian su propia
// plantilla y no cambiaban (el probador: «NOT WORKING»). Ahora se engancha UPrimalInventoryComponent::GetCraftingSpeed, que el juego usa
// para el avance (CraftingItemSpeed, juego +0x22C / servidor +0x2F4, por el modificador del jugador si el inventario es de un personaje):
// sus dos salidas (juego 0x2E8019 y 0x2E8027 / servidor 0x34DF59 y 0x34DF67, 14 bytes cada una) saltan a un puente que hace lo mismo y
// llama a CraftSpeedAdjust, que multiplica solo si el inventario es de una de esas cuatro clases. Sirve para las piezas ya colocadas.
static const wchar_t* kCraftInv[4] = {
    L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Inventories/DAL_PrimalInventoryBP_Forge.Default__DAL_PrimalInventoryBP_Forge_C",
    L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Inventories/DAL_PrimalInventoryBP_Finery.Default__DAL_PrimalInventoryBP_Finery_C",
    L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Inventories/DAL_PrimalInventoryBP_MortarAndPestle.Default__DAL_PrimalInventoryBP_MortarAndPestle_C",
    L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Inventories/DAL_PrimalInventoryBP_HighLevel_MortarAndPestle.Default__DAL_PrimalInventoryBP_HighLevel_MortarAndPestle_C" };
static void* gCraftCls[4] = {}; static bool gCraftInit = false, gCraftHooked = false; static volatile float gCraftMul = 1.f;
static float CraftSpeedAdjust(void* comp, float v) {
    if (gGardenSpeed > 0.f && comp) {   // 1.27: en el equipo del jugador el mod no cambia CraftingItemSpeed y la barra salía casi llena y parada
        __try { wchar_t nm[96]; if (ObjName(*(void**)((char*)comp + 0x10), nm, 96) && wcsncmp(nm, L"DAL_PrimalInventoryBP_CompostBin_Enchanted", 42) == 0) return gGardenSpeed; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    if (gCraftMul == 1.f || !comp) return v;
    __try { for (void* c : gCraftCls) if (c && IsA(comp, c)) return v * gCraftMul; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return v;
}
static bool HookCraftExit(DWORD site, const unsigned char* insn8, unsigned char reg /*0x83 rbx, 0x87 rdi*/, unsigned char popByte) {
    unsigned char* c = (unsigned char*)gBase + site;
    if (memcmp(c, insn8, 8) != 0 || c[8] != 0x48 || c[9] != 0x83 || c[10] != 0xC4 || c[11] != 0x20 || c[12] != popByte || c[13] != 0xC3) return false;
    unsigned char* t = AllocNear(c, 64); if (!t) return false;
    int n = 0;
    memcpy(t + n, insn8, 8); n += 8;                                         // mulss/movss xmm0,[reg+campo]  (lo que hacía el juego)
    t[n++] = 0x0F; t[n++] = 0x28; t[n++] = 0xC8;                             // movaps xmm1, xmm0
    t[n++] = 0x48; t[n++] = 0x8B; t[n++] = (reg == 0x87) ? 0xCF : 0xCB;      // mov rcx, rdi / rbx
    t[n++] = 0x48; t[n++] = 0xB8; *(uint64_t*)(t + n) = (uint64_t)&CraftSpeedAdjust; n += 8;   // mov rax, CraftSpeedAdjust
    t[n++] = 0xFF; t[n++] = 0xD0;                                            // call rax (rsp alineada: el hueco de 0x20 es de esta función)
    t[n++] = 0x48; t[n++] = 0x83; t[n++] = 0xC4; t[n++] = 0x20; t[n++] = popByte; t[n++] = 0xC3;   // add rsp,20h; pop; ret
    unsigned char jmp[14] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0, 0xCC, 0xCC };   // mov rax, puente; jmp rax
    *(uint64_t*)(jmp + 2) = (uint64_t)t;
    return RawWrite(c, jmp, sizeof jmp);
}
static void PatchCraftSpeed() {
    if (!gCraftInit) {
        if (!gPvPActive) return;
        gCraftInit = true;
        int found = 0;
        for (int k = 0; k < 4; ++k) { char* cdo = LoadObj(kCraftInv[k]); gCraftCls[k] = cdo ? (void*)Q(cdo + 0x10) : nullptr; if (gCraftCls[k]) ++found; }
        const bool game = (A == &kGame);
        const DWORD e1 = game ? 0x2E8019 : 0x34DF59, e2 = game ? 0x2E8027 : 0x34DF67; const unsigned off = game ? 0x22C : 0x2F4;
        unsigned char mul8[8] = { 0xF3, 0x0F, 0x59, 0x83 }, mov8[8] = { 0xF3, 0x0F, 0x10, 0x83 }; memcpy(mul8 + 4, &off, 4); memcpy(mov8 + 4, &off, 4);
        gCraftHooked = found > 0 && HookCraftExit(e1, mul8, 0x83, 0x5B) && HookCraftExit(e2, mov8, 0x83, 0x5B);
        Log(L"fabricación: %d de 4 inventarios; GetCraftingSpeed %s", found, gCraftHooked ? L"enganchado" : L"NO enganchado (código distinto)");
    }
    float mul = 1.f;
    if (gPvPActive && gCraftHooked) { wchar_t v[32]; PvPSetting(L"StationCraftingSpeedMultiplier", L"2.0", v, 32); mul = (float)_wtof(v); if (mul < 0.1f || mul > 20.f) mul = 2.f; }
    if (mul == gCraftMul) return;
    gCraftMul = mul;
    Log(L"fabricación en forjas y trituradoras: x%.2f%s", mul, gPvPActive ? L" (StationCraftingSpeedMultiplier)" : L" (como el juego)");
}
static void ApplySessionMods(const wchar_t* why);
static uint64_t HookLoadMods(void* self, uint64_t a2, uint64_t a3, uint64_t a4) {
    if (!(a3 & 0xFF)) gJoining = false;   // partida propia o servidor: manda el ActiveMods de este equipo (r8b = 1 solo al unirse)
    __try { ApplySessionMods(gJoining ? L"servidor" : L"ActiveMods"); if (!gJoining && gServerRules) UseOwnRules(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al aplicar los mods de la sesión)"); }
    RawArray mine = { nullptr, 0, 0 }; bool useMine = false;
    __try {
        Log(L"carga de mods");
        useMine = BuildModList((const RawArray*)a2, &mine);
        PreloadModPlus();
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al preparar la carga; se usa la lista del juego)"); useMine = false; }
    // Con el salto anulado, el juego llega aquí también con la lista vacía: si no hay nada que añadir se hace lo de siempre (no cargar).
    const RawArray* orig = (const RawArray*)a2;
    if (!useMine && (!Readable(orig, sizeof(RawArray)) || orig->Num <= 0)) { Log(L"  ningún mod que cargar"); return 0; }
    InterlockedExchange(&gInLoadMods, 1);
    uint64_t r = gOriginal(self, useMine ? (uint64_t)&mine : a2, a3, a4);
    InterlockedExchange(&gInLoadMods, 0);
    Log(L"  fin de la carga de mods (resultado %llu)", (unsigned long long)(r & 0xFF));
    __try { PatchItemStacks(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al cambiar el apilado de objetos)"); }
    __try { PatchTowerLights(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al quitar las luces de las torres)"); }
    __try { PatchPvPStations(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error en el Hub y el Generador de PURE PvP)"); }
    __try { PatchOwlRune(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error en las runas de forma)"); }
    __try { PatchTowerStacking(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al impedir apilar torres)"); }
    __try { PatchCraftSpeed(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error en la velocidad de fabricación)"); }
    __try { ResolvePetrified(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    __try { ResolveBolaServer(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
static bool InstallLoadModsHook() {
    uint64_t* slot = (uint64_t*)(gBase + A->loadModsSlot);
    if (*slot != (uint64_t)(gBase + A->loadMods)) { Log(L"la tabla virtual no apunta a LoadGameMods: no se toca"); return false; }
    gOriginal = (LoadModsFn)(gBase + A->loadMods);
    DWORD old; if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) return false;
    *slot = (uint64_t)&HookLoadMods;
    VirtualProtect(slot, 8, old, &old);
    return true;
}

// Sin mods con ID bajo, la lista del juego llega vacía y no llama a LoadGameMods: se anula ese salto (jle rel8 -> 90 90).
static bool PatchEmptyListSkip() {
    unsigned char* p = (unsigned char*)(gBase + A->loadModsSkip);
    unsigned char expect[16]; int ne = HexToBytes(A->skipHex, expect);
    if (memcmp(p, expect, ne) != 0) { Log(L"el salto de la lista vacía no es el esperado: no se toca"); return false; }
    DWORD old; if (!VirtualProtect(p, 2, PAGE_EXECUTE_READWRITE, &old)) return false;
    p[0] = 0x90; p[1] = 0x90;
    VirtualProtect(p, 2, old, &old); FlushInstructionCache(GetCurrentProcess(), p, 2);
    return true;
}

// 1.14: unirse a un servidor. UEngine::TickWorldTravel (juego 0x17FF0B9...) recibe la lista de mods del servidor en
// UPendingNetGame+0xE0 (TArray<uint64>, un mensaje por mod con su ID completo), busca sus datos y, si encuentra alguno, llama a
// LoadGameMods con r8b = 1. Los mods con ID alto no los encuentra: la lista queda vacía, la llamada se salta y el cliente entra sin las
// recetas ni los datos del mod. Además el cargador solo miraba el ActiveMods del jugador: sin el mod puesto ahí, la recogida, el Heavy
// Cannon, el candado, la música... no existían en su equipo. Se anota la lista del servidor (0x17FFD5B, rdi = FWorldContext) y se anula
// el salto (0x17FFE64). Si el servidor no envía ninguna, se usa el ActiveMods local, como antes.
static void OnServerMods(char* png) {
    __try {
        gJoining = false; gNumServerMods = 0;
        RawArray* a = png && Readable(png + 0xE0, 16) ? (RawArray*)(png + 0xE0) : nullptr;
        if (a && a->Num > 0 && a->Num <= 64 && Readable(a->Data, (size_t)a->Num * 8)) {
            for (int i = 0; i < a->Num; ++i) {
                uint64_t id = ((uint64_t*)a->Data)[i]; if ((id >> 32) == 0xFFFFFFFFull) id &= 0xFFFFFFFFull;
                gServerMods[gNumServerMods++] = id; Log(L"unión a un servidor: lleva el mod %llu", (unsigned long long)id);
            }
            gJoining = true;
        } else Log(L"unión a un servidor: no envía lista de mods; se usa el ActiveMods de este equipo");
        ApplySessionMods(gJoining ? L"servidor" : L"ActiveMods");
        if (gServerRules) UseOwnRules();   // 1.16: hasta que este servidor envíe las suyas
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"unión a un servidor: error al leer su lista de mods"); }
}
static bool PatchJoin() {
    if (A != &kGame) return false;
    unsigned char pre[] = { 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x8F, 0x90, 0x01, 0, 0, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20 };
    void* fn = (void*)&OnServerMods; memcpy(pre + 13, &fn, 8);   // sub rsp,20h; mov rcx,[rdi+190h]; mov rax,fn; call rax; add rsp,20h
    if (!Bridge(0x17FFD5B, "488b87900100004439b0e8000000", 14, pre, sizeof pre)) return false;
    const unsigned char nop2[2] = { 0x90, 0x90 };
    return PatchBytes(0x17FFE64, "7e38", nop2, 2, 0);
}
// 1.14: cierre del servidor con los Soul Bind Scrolls. El juego guarda por jugador dos listas de objetos que conserva al morir o viajar
// entre nodos: 1 = ligados al alma (+0x18, número +0x20), 2 = los demás (+0x28, número +0x30). Al guardar la lista 2 (servidor 0x583A80) la
// vacía quitando tantos elementos como tiene la lista 1 (copia y pega del juego): si la 2 tiene menos, memmove con tamaño negativo y
// cierre. Con botín completo la 2 está siempre vacía, así que un solo objeto ligado cerraba el servidor. Se corrige el desplazamiento
// («mov r8d,[rax+20h]» -> «[rax+30h]»). Es un fallo del juego: se aplica siempre.
static bool PatchSoulBind() {
    const unsigned char num2 = 0x30;
    return PatchBytes((A == &kGame) ? 0x51C2D6 : 0x583B98, "448b4020488d782833d2488bcf", &num2, 1, 3);
}

// Community Fixes CF-017 (1.2): la piedra de revivir («Bola de Neutra») podía capturar a una mascota mientras el estanque la revive
// (la mascota reaparecía revivida al instante al soltarla). En AShooterCharacter::SavePetParam (RVA 0x4B1810) la criatura objetivo
// está en rax en 0x4B197F, donde el juego ya comprueba otra marca (+0x16F0 & 0x200, error 0x12). Se añade antes: si la criatura
// tiene bIsReviveBusy (+0x16FC & 2; lo pone RevivePetFromRock y lo quita UpdatePetShadow), se rechaza con el error 7 del juego.
// En el servidor los campos de la criatura están 0xC0 más adelante (+0x17B0 / +0x17BC): van en la tabla de direcciones.
static bool PatchReviveCapture() {
    unsigned char* p = (unsigned char*)(gBase + A->savePetCheck);
    const uint8_t fl0 = (uint8_t)A->dinoFlagsOff, fl1 = (uint8_t)(A->dinoFlagsOff >> 8);
    const int32_t disp = (int32_t)(A->petErrGlobal - (A->savePetCheck + 18));   // mov eax,[rip+disp] termina en +18
    unsigned char expect[18] = { 0xF7,0x80,fl0,fl1,0x00,0x00,0x00,0x02,0x00,0x00, 0x74,0x10, 0x8B,0x05 };
    memcpy(expect + 14, &disp, 4);
    if (memcmp(p, expect, sizeof(expect)) != 0) { Log(L"captura en el estanque: bytes inesperados, no se toca"); return false; }
    unsigned char* t = (unsigned char*)VirtualAlloc(nullptr, 128, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) return false;
    int n = 0;
    auto absjmp = [&](DWORD rva) { t[n++] = 0xFF; t[n++] = 0x25; *(uint32_t*)(t + n) = 0; n += 4; *(uint64_t*)(t + n) = (uint64_t)(gBase + rva); n += 8; };
    const unsigned char a[] = { 0xF6,0x80,(uint8_t)A->reviveBusyOff,(uint8_t)(A->reviveBusyOff >> 8),0x00,0x00,0x02, 0x74,0x0E };
    memcpy(t + n, a, sizeof(a)); n += sizeof(a);                                                                           // test byte [rax+busy],2 ; jz +14
    absjmp(A->savePetErr7);                                                                                                 // reviviendo: error 7
    const unsigned char b[] = { 0xF7,0x80,fl0,fl1,0x00,0x00,0x00,0x02,0x00,0x00, 0x74,0x1C }; memcpy(t + n, b, sizeof(b)); n += sizeof(b);   // original
    t[n++] = 0xA1; *(uint64_t*)(t + n) = (uint64_t)(gBase + A->petErrGlobal); n += 8;                                      // mov eax,[abs] (era rip-relativo)
    const unsigned char c[] = { 0xB9,0x12,0x00,0x00,0x00 }; memcpy(t + n, c, sizeof(c)); n += sizeof(c);                    // mov ecx,0x12
    absjmp(A->savePetErr);
    absjmp(A->savePetOk);                                                                                                   // jz original
    DWORD old; if (!VirtualProtect(p, sizeof(expect), PAGE_EXECUTE_READWRITE, &old)) return false;
    p[0] = 0xFF; p[1] = 0x25; *(uint32_t*)(p + 2) = 0; *(uint64_t*)(p + 6) = (uint64_t)t;
    for (size_t i = 14; i < sizeof(expect); ++i) p[i] = 0xCC;
    VirtualProtect(p, sizeof(expect), old, &old); FlushInstructionCache(GetCurrentProcess(), p, sizeof(expect));
    return true;
}

// Community Fixes CF-024 (1.3): el juego genera la tienda de un comerciante una sola vez (al crearse) y no la rehace nunca, así que las
// listas nuevas que el mod pone en NpcTradeInventorySet no se veían en partidas existentes. Aviso del mod: justo después de copiar la
// lista a un comerciante, su Blueprint (CF_TraderFix_BP) llama a BPGetItemOfTemplate sobre ese componente con plantilla vacía y los dos
// primeros indicadores a true. Se redirige el «call FindItemOfTemplate» de esa función (solo esa llamada, la que viene de Blueprint) a un
// puente: si es el aviso, la primera vez en cada sesión para ese componente se llama a RefreshInitInventory (quita lo que tenía y la rehace
// con la lista actual) y se devuelve «ningún objeto»; si no, se salta a FindItemOfTemplate sin cambiar nada. Solo con Community Fixes
// (3846725168) entre los mods activos.
typedef void (*TradeRefreshFn)(void* comp);
// 1.18: PURE PvP quiere las tiendas del juego (lo que tienen y cómo se reponen). Con PURE PvP el aviso de CF (r9b = 1) se ignora: CF ya no
// rehace las tiendas en cada arranque. Lo que CF dejó en un servidor que ya lo usaba se arregla UNA vez: PvP_TraderReset_BP avisa a 1 s
// (antes de que CF_TraderFix_BP cambie las listas, a los 5 s) con r9b = 0 y la tienda se rehace con la lista del mapa. Que ya se hizo se
// guarda en Saved\PurePvP_VanillaShops.txt; si luego CF rehace las tiendas sin PURE PvP, ese fichero se borra.
static void* gTradeDone[1024]; static int gTradeDoneN = 0; static bool gTradeEnabled = false;
static bool ArraySane(const char* a) { if (!Readable(a, 16)) return false; int n = *(const int*)(a + 8), m = *(const int*)(a + 12); return n >= 0 && n <= 4096 && m >= n; }
static int gTradeVanilla = -1;   // con PURE PvP: -1 sin decidir, 1 esta sesión devuelve las tiendas al juego, 0 ya estaban
static void TradeMarker(wchar_t* out) { wchar_t dir[MAX_PATH]; ExeDir(dir); swprintf_s(out, MAX_PATH, L"%s\\..\\..\\Saved\\PurePvP_VanillaShops.txt", dir); }
static void TradeSignal(void* comp, int kind) {
    if (!gTradeEnabled || !comp) return;
    if (gPvPActive) {
        if (kind != 0) return;
        if (gTradeVanilla < 0 || gTradeVanilla == 2) {
            wchar_t m[MAX_PATH]; TradeMarker(m);
            gTradeVanilla = GetFileAttributesW(m) == INVALID_FILE_ATTRIBUTES ? 1 : 0;
            if (gTradeVanilla) {
                HANDLE h = CreateFileW(m, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (h != INVALID_HANDLE_VALUE) { const char t[] = "PURE PvP: the vendors were reset to the game's own lists. Delete this file to reset them again.\r\n"; DWORD w; WriteFile(h, t, sizeof t - 1, &w, nullptr); CloseHandle(h); }
            }
            Log(gTradeVanilla ? L"tiendas: PURE PvP las devuelve una vez a las listas del juego (%s)" : L"tiendas: ya son las del juego (%s existe), no se tocan", m);
        }
        if (!gTradeVanilla) return;
    } else {
        if (kind != 1 || !gCFActive) return;
        if (gTradeVanilla != 2) { wchar_t m[MAX_PATH]; TradeMarker(m); if (DeleteFileW(m)) Log(L"tiendas: Community Fixes las rehace; se borra %s", m); gTradeVanilla = 2; }
    }
    const char* c = (const char*)comp + A->tradeLists;
    if (!ArraySane(c) || !ArraySane(c + 0x10) || !ArraySane(c + 0x20)) { Log(L"aviso de tienda sobre algo que no parece una tienda: no se toca"); return; }
    for (int i = 0; i < gTradeDoneN; ++i) if (gTradeDone[i] == comp) return;
    if (gTradeDoneN < 1024) gTradeDone[gTradeDoneN++] = comp;
    __try { reinterpret_cast<TradeRefreshFn>(gBase + A->tradeRefresh)(comp); Log(gPvPActive ? L"tienda devuelta a la lista del juego (PURE PvP; %d en esta sesión)" : L"tienda rehecha con su lista nueva (%d en esta sesión)", gTradeDoneN); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al rehacer una tienda)"); }
}
static unsigned char* AllocNear(unsigned char* target, size_t size) {   // para que un call rel32 desde el ejecutable llegue (±2 GB)
    MEMORY_BASIC_INFORMATION mi; unsigned char* p = (unsigned char*)((uintptr_t)target & ~(uintptr_t)0xFFFF);
    for (int i = 0; i < 0x4000; ++i, p += 0x10000) {
        if (!VirtualQuery(p, &mi, sizeof mi)) continue;
        if (mi.State == MEM_FREE) { void* r = VirtualAlloc(p, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (r) return (unsigned char*)r; }
    }
    return nullptr;
}
static bool PatchTradeSignal() {
    unsigned char* call = (unsigned char*)(gBase + A->tradeCall);
    if (call[0] != 0xE8 || call + 5 + *(int32_t*)(call + 1) != (unsigned char*)(gBase + A->tradeFind)) { Log(L"tiendas: la llamada de BPGetItemOfTemplate no es la esperada, no se toca"); return false; }
    const unsigned char want[] = { 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41 };   // prólogo de RefreshInitInventory
    if (memcmp(gBase + A->tradeRefresh, want, sizeof(want)) != 0) { Log(L"tiendas: RefreshInitInventory no es el esperado, no se toca"); return false; }
    unsigned char* t = AllocNear(call + 0x10000000, 128); if (!t) t = AllocNear((unsigned char*)gBase, 128);
    if (!t || llabs((long long)(t - (call + 5))) > 0x7FFF0000LL) { Log(L"tiendas: sin memoria cerca del ejecutable"); return false; }
    const unsigned char code[] = {
        0x48, 0x85, 0xD2,                   // test rdx, rdx            (plantilla vacía)
        0x75, 0x1B,                         // jnz original
        0x41, 0x80, 0xF8, 0x01,             // cmp r8b, 1
        0x75, 0x15,                         // jne original
        0x41, 0x0F, 0xB6, 0xD1,             // movzx edx, r9b           (1 = aviso de CF, 0 = de PURE PvP)
        0x48, 0x83, 0xEC, 0x28,             // sub rsp, 28h
        0xFF, 0x15, 0x15, 0, 0, 0,          // call [rip+15h] -> TradeSignal(rcx, edx)
        0x48, 0x83, 0xC4, 0x28,             // add rsp, 28h
        0x31, 0xC0,                         // xor eax, eax             (ningún objeto)
        0xC3,                               // ret
        0xFF, 0x25, 0, 0, 0, 0 };           // original: jmp [rip+0] -> FindItemOfTemplate
    memcpy(t, code, sizeof code); int n = sizeof code;
    *(uint64_t*)(t + n) = (uint64_t)(gBase + A->tradeFind); n += 8;    // destino del jmp
    if (n != 46) { Log(L"tiendas: puente mal formado"); return false; }
    *(uint64_t*)(t + n) = (uint64_t)&TradeSignal; n += 8;               // puntero del call: rip tras el call (t+25) + 0x15 = t+46
    DWORD old; if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(int32_t*)(call + 1) = (int32_t)(t - (call + 5));
    VirtualProtect(call, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), call, 5);
    uint64_t act[64]; int na = ReadActiveMods(act, 64);
    for (int i = 0; i < na; ++i) if (act[i] == 3846725168ull || act[i] == 3853879694ull) gTradeEnabled = true;
    return true;
}

// Community Fixes CF-021 y CF-016 (1.4). Se cambian entradas de dos tablas virtuales (no el código): las clases Blueprint usan la tabla
// de su clase nativa. Solo con Community Fixes (3846725168) entre los mods activos.
//  CF-021: las esencias de espíritu (PrimalItemResource_FlameArmorElement_Base: fuego, escarcha, tierra...) recargaban las botas de llama
//   (PrimalItem_FlameArmor_Base) con cualquier esencia y no se gastaban: CanUseWithItemSource no mira ElementItem de la armadura (las botas
//   piden la de fuego) y ni Used ni UseItemOntoItem restan la esencia. Ahora CanUseWithItemSource (entrada 110) exige que la clase de la
//   esencia sea ElementItem o derive de ella, y Used (entrada 98), si recargó, resta una con IncrementItemQuantity(-1) (solo hace algo con
//   autoridad; con 0 la quita del inventario). Campos (iguales en juego y servidor): ElementItem +0xA38, carga +0x690, máximo +0xA40,
//   cantidad +0x738, UClass::SuperStruct +0x30, clase del objeto +0x10.
//  CF-016: un hechizo (cabeza de bastón, +0x46C bit 0) toma la calidad del bastón equipado solo al empuñarlo (ServerUseWeaponItem); si el
//   bastón se equipa o se quita después, el hechizo empuñado seguía igual. Al equipar o quitar un bastón (MyEquipmentType +0x1C2 = 10, 11
//   o 12; entradas 65 y 67 de UPrimalItem), si el arma empuñada del dueño es un hechizo de ese tipo (+0x6C8: 1 -> 10, 2 -> 11, si no 12),
//   se hace lo mismo que ServerUseWeaponItem: enlace en +0x6D0 y copia de la calidad (+0x2F8, +0x298, +0x658 x16, +0x668, +0x66C) y
//   actualización (virtual +0x200), o ResetUSStaffItemQuality al quitarlo. Solo con autoridad.
typedef bool (*CanUseFn)(void*, void*);
typedef void (*UsedFn)(void*, void*, int);
typedef void (*ItemFn)(void*);
typedef bool (*ObjPredFn)(void*);
typedef void* (*ObjFn)(void*);
typedef int (*IncQtyFn)(void*, int, bool, bool, bool, bool, bool);
typedef void (*UpdateFn)(void*, bool);
static CanUseFn gEssCanUseOrig = nullptr; static UsedFn gEssUsedOrig = nullptr;
static ItemFn gEquippedOrig = nullptr, gUnequippedOrig = nullptr;
static volatile LONG gLogged021 = 0, gLogged016 = 0;
template <class T> static T& F(void* o, DWORD off) { return *reinterpret_cast<T*>(static_cast<char*>(o) + off); }

static bool ElementMatches(void* ess, void* armor) {
    void* want = F<void*>(armor, 0xA38);
    if (!want) return true;                       // la armadura no pide ninguna: como antes
    void* c = F<void*>(ess, 0x10);
    for (int i = 0; c && i < 64; ++i) {
        if (c == want) return true;
        if (!Readable(static_cast<char*>(c) + 0x30, 8)) break;
        c = F<void*>(c, 0x30);
    }
    return false;
}
static bool HookEssCanUse(void* self, void* target) {
    bool r = gEssCanUseOrig(self, target);
    if (r && gCFActive && target) {
        __try { if (reinterpret_cast<ObjPredFn>(gBase + A->isFlameArmor)(target) && !ElementMatches(self, target)) r = false; }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return r;
}
static void HookEssUsed(void* self, void* target, int a3) {
    bool consume = false; int q0 = 0;
    if (gCFActive && target) {
        __try {
            if (reinterpret_cast<ObjPredFn>(gBase + A->isFlameArmor)(target)) {
                if (!ElementMatches(self, target)) return;                         // esencia equivocada: no recarga
                consume = F<int>(target, 0x690) != F<int>(target, 0xA40);          // va a recargar
                q0 = F<int>(self, 0x738);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { consume = false; }
    }
    gEssUsedOrig(self, target, a3);
    if (!consume) return;
    __try {
        if (F<int>(self, 0x738) == q0) {                                           // nadie la ha restado ya
            reinterpret_cast<IncQtyFn>(gBase + A->incQty)(self, -1, true, false, false, false, false);
            if (InterlockedIncrement(&gLogged021) <= 20) Log(L"CF-021: esencia gastada al recargar una armadura de llamas");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"CF-021: error al restar la esencia"); }
}
static void StaffChanged(void* staff, bool on) {
    __try {
        uint8_t t = F<uint8_t>(staff, 0x1C2);
        if (t < 10 || t > 12) return;
        void* owner = reinterpret_cast<ObjFn>(gBase + A->getOwner)(staff);
        if (!owner || F<uint8_t>(owner, A->roleOff) < 3) return;                   // solo con autoridad
        void* ch = reinterpret_cast<ObjFn>(gBase + A->castChar)(owner);
        if (!ch || !Readable(static_cast<char*>(ch) + A->curWeaponOff, 8)) return;
        void* w = F<void*>(ch, A->curWeaponOff);
        if (!w || !Readable(static_cast<char*>(w) + A->assocItemOff, 8)) return;
        void* sp = F<void*>(w, A->assocItemOff);
        if (!sp || sp == staff || !Readable(sp, 0x6D8) || !(F<uint8_t>(sp, 0x46C) & 1)) return;
        uint8_t e = F<uint8_t>(sp, 0x6C8), want = e == 1 ? 10 : e == 2 ? 11 : 12;
        if (want != t) return;
        if (on) {
            F<void*>(sp, 0x6D0) = staff;
            F<uint8_t>(sp, 0x2F8) = F<uint8_t>(staff, 0x2F8);
            F<int32_t>(sp, 0x298) = F<int32_t>(staff, 0x298);
            memcpy(static_cast<char*>(sp) + 0x658, static_cast<char*>(staff) + 0x658, 16);
            F<int32_t>(sp, 0x668) = F<int32_t>(staff, 0x668);
            F<uint16_t>(sp, 0x66C) = F<uint16_t>(staff, 0x66C);
            void** vt = F<void**>(sp, 0);
            reinterpret_cast<UpdateFn>(vt[0x200 / 8])(sp, false);
        } else {
            if (F<void*>(sp, 0x6D0) == staff) F<void*>(sp, 0x6D0) = nullptr;
            reinterpret_cast<ItemFn>(gBase + A->resetStaff)(sp);
        }
        if (InterlockedIncrement(&gLogged016) <= 20) Log(L"CF-016: bastón %s con un hechizo empuñado: calidad del hechizo %s", on ? L"equipado" : L"quitado", on ? L"tomada del bastón" : L"restaurada");
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"CF-016: error al actualizar el hechizo empuñado"); }
}
static void HookEquipped(void* item) { gEquippedOrig(item); if (gCFActive) StaffChanged(item, true); }
static void HookUnequipped(void* item) { gUnequippedOrig(item); if (gCFActive) StaffChanged(item, false); }

static bool PatchSlot(DWORD vt, int slot, DWORD expect, void* hook, void** orig, const wchar_t* what) {
    uint64_t* p = reinterpret_cast<uint64_t*>(gBase + vt) + slot;
    if (*p != reinterpret_cast<uint64_t>(gBase + expect)) { Log(L"%s: la tabla virtual no es la esperada, no se toca", what); return false; }
    DWORD old; if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) return false;
    *orig = reinterpret_cast<void*>(*p); *p = reinterpret_cast<uint64_t>(hook);
    VirtualProtect(p, 8, old, &old);
    return true;
}
static bool PatchElementAndStaff(bool& staff) {
    uint64_t act[64]; int na = ReadActiveMods(act, 64);
    for (int i = 0; i < na; ++i) { if (act[i] == 3846725168ull) gCFActive = true; if (act[i] == 3853879694ull) gPvPActive = true; }
    // Se comprueban las cuatro entradas antes de tocar ninguna.
    const uint64_t* ev = reinterpret_cast<const uint64_t*>(gBase + A->essVt); const uint64_t* iv = reinterpret_cast<const uint64_t*>(gBase + A->itemVt);
    const uint64_t b = reinterpret_cast<uint64_t>(gBase);
    bool okE = ev[98] == b + A->essUsed && ev[110] == b + A->essCanUse;
    bool okI = iv[65] == b + A->itemEquipped && iv[67] == b + A->itemUnequipped;
    bool element = okE && PatchSlot(A->essVt, 110, A->essCanUse, (void*)&HookEssCanUse, (void**)&gEssCanUseOrig, L"esencias")
                       && PatchSlot(A->essVt, 98, A->essUsed, (void*)&HookEssUsed, (void**)&gEssUsedOrig, L"esencias");
    staff = okI && PatchSlot(A->itemVt, 65, A->itemEquipped, (void*)&HookEquipped, (void**)&gEquippedOrig, L"bastones")
                && PatchSlot(A->itemVt, 67, A->itemUnequipped, (void*)&HookUnequipped, (void**)&gUnequippedOrig, L"bastones");
    if (!okE) Log(L"esencias: la tabla virtual no es la esperada, no se toca");
    if (!okI) Log(L"bastones: la tabla virtual no es la esperada, no se toca");
    return element;
}

// ---------------- 1.5: alianzas, música de combate, guía de tareas y órdenes del menú de Community Fixes ----------------
static wchar_t gSettingsPath[MAX_PATH];   // Saved\DNLModLoader\settings.ini: opciones del jugador (las cambia el menú del mod)
static volatile LONG gCombatMusic = 0;    // 0 = sin música de combate (por defecto con Community Fixes)
static bool gPreventAlliances = false;

// 1.14: las reglas pueden cambiar sin cerrar el juego (otra partida, o un servidor con otros mods). Lo que se escribe mientras gRecord > 0
// queda apuntado en su grupo (1 = PURE PvP, 2 = guía de tareas) para quitarlo y volver a ponerlo con ToggleGroup.
struct CodeEdit { unsigned char* p; unsigned char on[16], off[16]; size_t n; int group; };
static CodeEdit gEdits[128]; static int gNumEdits = 0, gRecord = 0; static bool gGroupOn[3] = { false, true, true };
static bool RawWrite(void* p, const void* bytes, size_t n) {
    DWORD old; if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(p, bytes, n); VirtualProtect(p, n, old, &old); FlushInstructionCache(GetCurrentProcess(), p, n); return true;
}
static bool WriteCode(void* p, const void* bytes, size_t n) {
    if (gRecord && n <= 16 && gNumEdits < 128) {
        CodeEdit& e = gEdits[gNumEdits++]; e.p = (unsigned char*)p; e.n = n; e.group = gRecord; memcpy(e.off, p, n); memcpy(e.on, bytes, n);
    }
    return RawWrite(p, bytes, n);
}
static void ToggleGroup(int g, bool on) {
    if (gGroupOn[g] == on) return;
    gGroupOn[g] = on; int k = 0;
    for (int i = 0; i < gNumEdits; ++i) if (gEdits[i].group == g) { RawWrite(gEdits[i].p, on ? gEdits[i].on : gEdits[i].off, gEdits[i].n); ++k; }
    Log(L"reglas del grupo %d %s (%d cambios)", g, on ? L"puestas otra vez" : L"quitadas", k);
}
// Sustituye un «call [rax+disp32]» de 6 bytes por «call puente; nop». El puente salta a 'target' (función C con los mismos argumentos).
static bool RedirectIndirectCall(DWORD rva, const char* expectedHex, void* target) {
    unsigned char want[8]; int n = HexToBytes(expectedHex, want);
    unsigned char* call = (unsigned char*)gBase + rva;
    if (n != 6 || memcmp(call, want, 6) != 0) return false;
    unsigned char* t = AllocNear(call + 0x10000000, 32); if (!t) t = AllocNear((unsigned char*)gBase, 32);
    if (!t || llabs((long long)(t - (call + 5))) > 0x7FFF0000LL) return false;
    t[0] = 0xFF; t[1] = 0x25; *(uint32_t*)(t + 2) = 0; *(uint64_t*)(t + 6) = (uint64_t)target;   // jmp [rip+0] -> target
    unsigned char code[6] = { 0xE8, 0, 0, 0, 0, 0x90 }; *(int32_t*)(code + 1) = (int32_t)(t - (call + 5));
    return WriteCode(call, code, 6);
}

// Alianzas. El juego tiene la opción PreventTribeAlliances ([ServerSettings] de GameUserSettings.ini) pero nunca la aplica: se podían crear
// alianzas igualmente. Con Community Fixes activo y la opción en True: crear una alianza no hace nada y AreTribesAllied (la que usan
// IsAlliedWithOtherTeam y el resto del servidor) responde que no para las alianzas que ya existían.
typedef bool (*AlliedFn)(void*, int, int);
static AlliedFn gAlliedOrig = nullptr;
static volatile LONG gLoggedAlliance = 0;
static bool SameCFTeam(int a, int b, bool* dmgOff);
static bool HookAreTribesAllied(void* gm, int a, int b) {
    if (gCFActive && a != b && SameCFTeam(a, b, nullptr)) return true;   // 1.7: equipos de Community Fixes
    if (gCFActive && gPreventAlliances) return false;
    return gAlliedOrig(gm, a, b);
}
static void HookNewAlliance(void* ps, void* name) {
    if (gCFActive && gPreventAlliances) {
        if (InterlockedIncrement(&gLoggedAlliance) <= 20) Log(L"alianzas: petición de crear una alianza rechazada (PreventTribeAlliances=True)");
        return;
    }
    void** vt = *(void***)ps; reinterpret_cast<void (*)(void*, void*)>(vt[0x890 / 8])(ps, name);
}
static bool ReadPreventAlliances() {
    wchar_t dir[MAX_PATH]; ExeDir(dir);
    wchar_t ini[MAX_PATH]; swprintf_s(ini, L"%s\\..\\..\\Saved\\Config\\%s\\GameUserSettings.ini", dir, A->cfg);
    wchar_t v[32]; GetPrivateProfileStringW(L"ServerSettings", L"PreventTribeAlliances", L"False", v, 32, ini);
    return _wcsicmp(v, L"True") == 0 || wcscmp(v, L"1") == 0;
}
static bool PatchAlliances() {
    gPreventAlliances = ReadPreventAlliances();
    bool a = PatchJump(A->areTribesAllied, "48895c24084889742410574883ec20", (void*)&HookAreTribesAllied, 15, (void**)&gAlliedOrig);
    bool b = RedirectIndirectCall(A->newAllianceCall, "ff9090080000", (void*)&HookNewAlliance);
    if (!b) Log(L"alianzas: la llamada de crear alianza no es la esperada, no se toca");
    return a && b;
}

// Música de combate (solo el juego). UPrimalGameData::GetCombatMusic elige CombatMusicDay (+0x1198) o CombatMusicNight (+0x11A0) según la
// hora; quien la llama, si recibe nada, sigue con la música normal de la zona. Se sustituye entera por esta copia, que devuelve nada si
// el jugador la tiene desactivada (por defecto con Community Fixes; se cambia desde el menú del mod: orden «CF.CombatMusic 0|1»).
typedef void* (*DayInfoFn)(void*);
static void* HookCombatMusic(void* gd, void* ctx) {
    if (gCFActive && !gCombatMusic) return nullptr;
    char* g = (char*)gd;
    char* t = (char*)reinterpret_cast<DayInfoFn>(gBase + A->dayNightInfo)(ctx);
    if (!t) return *(void**)(g + 0x1198);
    float len = *(float*)(t + 0x4E4), start = *(float*)(t + 0x4DC), now = *(float*)(t + 0x450);
    if (!(now > start / len)) return *(void**)(g + 0x11A0);
    if (now < len * *(float*)(t + 0x4E0)) return *(void**)(g + 0x1198);
    return *(void**)(g + 0x11A0);
}
static bool PatchCombatMusic() {
    if (!A->combatMusic) return false;
    return PatchJump(A->combatMusic, "40534883ec20488bd9488bcae8", (void*)&HookCombatMusic, 14, nullptr);
}

// Guía de tareas (solo el juego): la mujer con el cartel «pulsa O para abrir las tareas» es el panel TaskPermanentTxt de InfoWindowHUD.
// El juego lo oculta al crearlo y lo muestra en tres sitios; con Community Fixes esos tres lo dejan oculto (visibilidad 2 = Hidden).
// El resto de la ventana (tareas, avisos, desbloqueos) no cambia.
static bool PatchQuestGuide() {
    if (!A->guide[0] || !(gCFActive || gPvPActive)) return false;   // 1.10: también con PURE PvP
    const struct { int at; unsigned char was; } site[3] = { { 4, 0 }, { 3, 3 }, { 4, 0 } };
    const unsigned char op[3][3] = { { 0xC6, 0x44, 0x24 }, { 0xC6, 0x45, 0x18 }, { 0xC6, 0x44, 0x24 } };
    for (int i = 0; i < 3; ++i) {
        unsigned char* p = (unsigned char*)gBase + A->guide[i];
        if (memcmp(p, op[i], 3) != 0 || p[site[i].at] != site[i].was) { Log(L"guía de tareas: el código no es el esperado, no se toca"); return false; }
    }
    unsigned char hidden = 2;
    for (int i = 0; i < 3; ++i) if (!WriteCode((unsigned char*)gBase + A->guide[i] + site[i].at, &hidden, 1)) return false;
    return true;
}

// Órdenes del menú de Community Fixes (solo el juego). Los Blueprints del mod llaman a ExecuteConsoleCommand con «CF.<Opción> <valor>»;
// el cargador las atiende y guarda la opción en settings.ini. Las demás órdenes siguen su camino normal.
typedef void (*ExecCmdFn)(void*, FStr*, void*);
static ExecCmdFn gExecOrig = nullptr;
static void LoadSettings() {
    gCombatMusic = GetPrivateProfileIntW(L"CommunityFixes", L"CombatMusic", 0, gSettingsPath) ? 1 : 0;
}
// «CF.OpenMenu»: abre el menú de pausa como ESC (la ventana Teams del mod pide abrirlo con la tecla N). pc = el jugador local.
typedef void (*ToggleMenuFn)(void*);
static void OpenMenu(void* pc) {
    static int ok = -1;
    if (ok < 0) { unsigned char w[16]; int n = HexToBytes("40534883ec20488bd9", w); ok = (A->toggleMenu && memcmp(gBase + A->toggleMenu, w, n) == 0) ? 1 : 0;
                  if (!ok) Log(L"CF.OpenMenu: OnToggleInGameMenu no es el esperado; no se usa"); }
    if (!ok || !pc) return;
    __try { ((ToggleMenuFn)(gBase + A->toggleMenu))(pc); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"CF.OpenMenu: excepción al abrir el menú"); }
}
static void SetTeamMap(const wchar_t* list);
// 1.22: Enhanced Graphics. El singleton del mod manda «EG.Apply» en el cliente (nunca en un servidor dedicado) a los 10 s y a los 60 s;
// el cargador aplica las variables de consola del perfil elegido en settings.ini ([EnhancedGraphics] Profile=Performance|Quality|Ultra|Off).
// Las que el jugador ya fija en [SystemSettings] de su Engine.ini no se tocan. Valores: Performance, Quality, Ultra; nullptr = no se toca.
struct EGVar { const wchar_t* name; const wchar_t* v[3]; };
static const EGVar kEGVars[] = {
    { L"r.Shadow.DistanceScale",   { L"0.75", L"1.0",  L"1.5"  } },
    { L"r.Shadow.MaxResolution",   { nullptr, L"2048", L"4096" } },
    { L"r.Shadow.CSM.MaxCascades", { nullptr, L"4",    L"4"    } },
    { L"r.ViewDistanceScale",      { nullptr, L"1.5",  L"2.5"  } },
    { L"foliage.LODDistanceScale", { nullptr, L"1.5",  L"2.5"  } },
    { L"r.MaxAnisotropy",          { L"8",    L"16",   L"16"   } },
    { L"r.Streaming.PoolSize",     { nullptr, nullptr, L"3000" } },
    { L"r.Tonemapper.Sharpen",     { nullptr, L"0.4",  L"0.6"  } },   // nitidez (el antialiasing temporal suaviza el follaje)
    { L"r.StaticMeshLODDistanceScale", { nullptr, L"0.85", L"0.7" } }, // < 1: cada LOD original se usa hasta más lejos (menos pop-in)
    { L"r.GroundClutterRadius",    { nullptr, nullptr, L"30000" } },  // hierba hasta más lejos (el menú del juego llega a 20000)
    { L"r.HBAO.Enable",            { nullptr, nullptr, L"1"    } },   // HBAO+ de NVIDIA: el juego lo trae apagado (usa el SSAO normal)
};
static volatile LONG gEGCalls = 0;
static void EGApply(void* ctx, void* pc) {
    if (!gExecOrig) return;   // servidor dedicado: no se dibuja nada
    bool first = InterlockedIncrement(&gEGCalls) == 1;
    wchar_t prof[32] = {};
    GetPrivateProfileStringW(L"EnhancedGraphics", L"Profile", L"", prof, 32, gSettingsPath);
    if (!prof[0]) { wcscpy_s(prof, L"Quality"); WritePrivateProfileStringW(L"EnhancedGraphics", L"Profile", prof, gSettingsPath); }
    int idx = _wcsicmp(prof, L"Performance") == 0 ? 0 : _wcsicmp(prof, L"Quality") == 0 ? 1 : _wcsicmp(prof, L"Ultra") == 0 ? 2 :
              _wcsicmp(prof, L"Off") == 0 ? -1 : -2;
    if (idx == -2) { if (first) Log(L"Enhanced Graphics: perfil desconocido «%s» (Performance, Quality, Ultra u Off): no se cambia nada", prof); return; }
    if (idx == -1) { if (first) Log(L"Enhanced Graphics: perfil Off: no se cambia ninguna variable"); return; }
    wchar_t eng[MAX_PATH]; ExeDir(eng); wcscat_s(eng, L"\\..\\..\\Saved\\Config\\"); wcscat_s(eng, A->cfg); wcscat_s(eng, L"\\Engine.ini");
    // KeepEngineIni=0: el jugador pide que el perfil mande aunque su Engine.ini fije la variable (por defecto 1: se respeta la suya)
    bool keep = GetPrivateProfileIntW(L"EnhancedGraphics", L"KeepEngineIni", 1, gSettingsPath) != 0;
    wchar_t done[1024] = L"", kept[1024] = L"";
    for (const EGVar& v : kEGVars) {
        const wchar_t* val = v.v[idx]; if (!val) continue;
        wchar_t mine[64]; GetPrivateProfileStringW(L"SystemSettings", v.name, L"\x1", mine, 64, eng);
        if (keep && mine[0] != 1) { if (first) { wcscat_s(kept, v.name); wcscat_s(kept, L"="); wcscat_s(kept, mine); wcscat_s(kept, L" "); } continue; }
        wchar_t c[128]; swprintf_s(c, L"%s %s", v.name, val);
        FStr f{ c, (int32_t)wcslen(c) + 1, (int32_t)wcslen(c) + 1 };
        __try { gExecOrig(ctx, &f, pc); } __except (EXCEPTION_EXECUTE_HANDLER) { if (first) Log(L"Enhanced Graphics: excepción al aplicar %s", c); continue; }
        if (first) { wcscat_s(done, c); wcscat_s(done, L"; "); }
    }
    if (first) Log(L"Enhanced Graphics: perfil %s; aplicadas: %s| respetadas de tu Engine.ini: %s", prof, done[0] ? done : L"ninguna ",
                   !keep ? L"ninguna (KeepEngineIni=0)" : kept[0] ? kept : L"ninguna");
}
// Atiende «CF.<orden>» y «EG.Apply»; devuelve false si no es una orden de los mods (sigue su camino normal).
static bool HandleCF(void* ctx, FStr* cmd, void* pc) {
    const wchar_t* s = nullptr;
    __try { if (cmd && cmd->Data && cmd->Num > 3) s = cmd->Data; } __except (EXCEPTION_EXECUTE_HANDLER) { s = nullptr; }
    if (s && _wcsnicmp(s, L"EG.Apply", 8) == 0 && (s[8] == 0 || s[8] == L' ')) { EGApply(ctx, pc); return true; }
    if (s && _wcsnicmp(s, L"CF.", 3) == 0) {
        if (_wcsnicmp(s + 3, L"TeamMap", 7) == 0 && (s[10] == L' ' || s[10] == 0)) { SetTeamMap(s[10] ? s + 11 : L""); return true; }
        wchar_t key[64] = {}; int val = 0;
        if (swscanf_s(s + 3, L"%63s %d", key, (unsigned)_countof(key), &val) >= 1) {
            if (_wcsicmp(key, L"CombatMusic") == 0) {
                gCombatMusic = val ? 1 : 0;
                WritePrivateProfileStringW(L"CommunityFixes", L"CombatMusic", val ? L"1" : L"0", gSettingsPath);
                Log(L"opción del jugador: música de combate %s", val ? L"activada" : L"desactivada");
            } else if (_wcsicmp(key, L"OpenMenu") == 0) {
                OpenMenu(pc);
            } else Log(L"orden de Community Fixes desconocida: %s", key);
        }
        return true;
    }
    return false;
}
static void HookExecCmd(void* ctx, FStr* cmd, void* pc) {
    if (HandleCF(ctx, cmd, pc)) return;
    gExecOrig(ctx, cmd, pc);
}
static bool PatchConsole() {
    if (!A->execCmd) return false;
    return PatchJump(A->execCmd, "40534883ec30498bc0488bda4d85c0", (void*)&HookExecCmd, 15, (void**)&gExecOrig);
}

// ---------------- 1.7: Teams de Community Fixes ----------------
// El gestor de equipos del mod (CF_TeamsManager_BP) manda cada segundo «CF.TeamMap tt:equipo:daño,...»: una entrada por tribu o jugador sin
// tribu (su TargetingTeam) que está en un equipo; daño 1 = el equipo permite el daño entre sus miembros. Con eso, entre unidades del mismo
// equipo: AreTribesAllied dice que son aliados, las comprobaciones «¿es de este equipo?» de estructuras y criaturas dan acceso como en
// una tribu y, si el equipo no permite el daño, AShooterGameMode::AdjustDamage lo deja a 0. Todo solo con Community Fixes activo.
struct TeamEnt { int tt, team, dmg; };
static const int kMaxTeamEnts = 512;
static TeamEnt gTM[2][kMaxTeamEnts]; static volatile LONG gTMN[2] = { 0, 0 }; static volatile LONG gTMCur = 0;
static volatile LONG gTeamLogs = 0;
static const TeamEnt* FindTeam(int tt) {
    LONG c = gTMCur; LONG n = gTMN[c];
    for (LONG i = 0; i < n; ++i) if (gTM[c][i].tt == tt) return &gTM[c][i];
    return nullptr;
}
static bool SameCFTeam(int a, int b, bool* dmgOff) {
    if (!a || !b || a == b) return false;
    const TeamEnt* x = FindTeam(a); if (!x) return false;
    const TeamEnt* y = FindTeam(b); if (!y || x->team != y->team) return false;
    if (dmgOff) *dmgOff = x->dmg == 0;
    return true;
}
static void SetTeamMap(const wchar_t* list) {
    LONG nx = 1 - gTMCur; LONG n = 0;
    for (const wchar_t* p = list; *p && n < kMaxTeamEnts; ) {
        int tt = 0, team = 0, dmg = 0;
        if (swscanf_s(p, L"%d:%d:%d", &tt, &team, &dmg) == 3 && tt && team) { gTM[nx][n].tt = tt; gTM[nx][n].team = team; gTM[nx][n].dmg = dmg; ++n; }
        const wchar_t* c = wcschr(p, L','); if (!c) break; p = c + 1;
    }
    LONG cur = gTMCur; bool same = gTMN[cur] == n && memcmp(gTM[cur], gTM[nx], n * sizeof(TeamEnt)) == 0;
    gTMN[nx] = n; InterlockedExchange(&gTMCur, nx);
    if (!same && InterlockedIncrement(&gTeamLogs) <= 200) Log(L"equipos: %d tribus o jugadores en algún equipo", (int)n);
}
static int TeamOfActor(void* a) { return *(int*)((char*)a + A->teamOff); }

// AShooterGameMode::AdjustDamage(this, AActor* víctima, float& daño, const FDamageEvent&, AController* instigador, AActor* causante).
// Es corta y no usa direcciones relativas a RIP: se copia entera y la copia hace de original.
typedef void (*AdjustFn)(void*, void*, float*, void*, void*, void*);
static AdjustFn gAdjustOrig = nullptr; static volatile LONG gDmgLogs = 0;
// 1.12: PreventOfflinePvPConnectionInvincibleInterval (5 s por defecto): un jugador no recibe daño durante esos segundos tras conectarse.
// Hora de conexión = AShooterPlayerState::CurrentLoginTime (segundos Unix; se comprueba que lo sean) del PlayerState del personaje
// (APawn::PlayerState). Desplazamientos leídos de la reflexión al acabar LoadGameMods.
static volatile LONG gLoginLogs = 0;
static void PvPLoginProtect(void* victim, float* dmg) {
    if (*dmg <= 0.f || gPawnPSOff < 0 || gLoginOff < 0 || gLoginProtect <= 0) return;
    char* v = (char*)victim;
    if (!Readable(v + gPawnPSOff, 8)) return;
    char* ps = *(char**)(v + gPawnPSOff);
    if (!ps || !Readable(ps + gLoginOff, 4)) return;
    uint32_t login = *(uint32_t*)(ps + gLoginOff);
    long long now = (long long)_time64(nullptr), dt = now - (long long)login;
    if (login == 0 || dt < -60 || dt > 315360000LL) {   // no parece hora Unix: no se protege
        if (InterlockedIncrement(&gLoginLogs) <= 3) Log(L"conexión: CurrentLoginTime=%u no parece hora Unix (ahora %lld): sin protección", login, now);
        return;
    }
    if (dt < gLoginProtect) {
        *dmg = 0.f;
        if (InterlockedIncrement(&gLoginLogs) <= 20) Log(L"conexión: daño anulado (conectado hace %lld s; protección %.0f s)", dt, gLoginProtect);
    }
}
static void HookAdjustDamage(void* gm, void* victim, float* dmg, void* ev, void* inst, void* causer) {
    if (gCFActive && victim && dmg && gTMN[gTMCur] > 0) {
        __try {
            if (*dmg > 0.f) {
                int vt = TeamOfActor(victim); int at = inst ? TeamOfActor(inst) : causer ? TeamOfActor(causer) : 0;
                bool off = false;
                if (SameCFTeam(vt, at, &off) && off) {
                    *dmg = 0.f;
                    if (InterlockedIncrement(&gDmgLogs) <= 20) Log(L"equipos: daño entre miembros del mismo equipo anulado (%d -> %d)", at, vt);
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    if (gPvPActive && victim && dmg) { __try { PvPLoginProtect(victim, dmg); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    gAdjustOrig(gm, victim, dmg, ev, inst, causer);
}
// «¿Es de este equipo?» (interfaz de estructuras: equipo en this-0x234; de personajes y criaturas: this-0x414).
static bool HookLeafStruct(char* self, int team) { int own = *(int*)(self - 0x234); return own == team || (gCFActive && SameCFTeam(own, team, nullptr)); }
static bool HookLeafChar(char* self, int team) { int own = *(int*)(self - 0x414); return own == team || (gCFActive && SameCFTeam(own, team, nullptr)); }

// Servidor dedicado: su exec de ExecuteConsoleCommand lleva la función dentro. En «test r11, r11; jne» (r11 = jugador, la orden en
// [rsp+0x20]) se salta a un puente que llama a HandleCF y, si era una orden del mod, sigue en la limpieza de la cadena.
static bool ServerCF(FStr* cmd, void* pc) { return HandleCF(nullptr, cmd, pc); }
static bool PatchServerConsole() {
    if (!A->execInline) return false;
    unsigned char* site = (unsigned char*)gBase + A->execInline;
    const unsigned char want[] = { 0x4D, 0x85, 0xDB, 0x75, 0x14 }, cont[] = { 0x4D, 0x8B, 0x13 };
    if (memcmp(site, want, 5) != 0 || memcmp(site + 0x19, cont, 3) != 0) { Log(L"  ExecuteConsoleCommand del servidor no es el esperado"); return false; }
    unsigned char* t = AllocNear(site, 96); if (!t || llabs((long long)(t - (site + 5))) > 0x7FFF0000LL) return false;
    unsigned char c[] = {
        0x41, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8D, 0x4C, 0x24, 0x50, 0x4C, 0x89, 0xDA,   // push r11; sub rsp,28; lea rcx,[rsp+50]; mov rdx,r11
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0,                                         // mov rax, ServerCF; call rax
        0x48, 0x83, 0xC4, 0x28, 0x41, 0x5B, 0x84, 0xC0, 0x75, 0x21,                             // add rsp,28; pop r11; test al,al; jnz hecho
        0x4D, 0x85, 0xDB, 0x75, 0x0E,                                                           // test r11,r11; jnz sigue
        0xFF, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,                                         // jmp sin jugador (site+5)
        0xFF, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,                                         // sigue: jmp site+0x19
        0xFF, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };                                       // hecho: jmp site+0x5E
    static_assert(sizeof(c) == 83, "puente");
    *(uint64_t*)(c + 16) = (uint64_t)&ServerCF;
    *(uint64_t*)(c + 47) = (uint64_t)(site + 5); *(uint64_t*)(c + 61) = (uint64_t)(site + 0x19); *(uint64_t*)(c + 75) = (uint64_t)(site + 0x5E);
    memcpy(t, c, sizeof(c)); FlushInstructionCache(GetCurrentProcess(), t, sizeof(c));
    unsigned char j[5] = { 0xE9 }; *(int32_t*)(j + 1) = (int32_t)(t - (site + 5));
    return WriteCode(site, j, 5);
}
static bool gAdjustHooked = false;
static bool InstallAdjustDamage() {
    if (gAdjustHooked) return true;
    if (!A->adjustDamage) return false;
    static const char* kAdjHex = "4885d2745148895c2408574883ec20488b02488bf9488bca498bd8ff901007000084c07427488b4c24584885c9741d488b01ff900807000084c07410f30f1087";
    unsigned char* f = (unsigned char*)gBase + A->adjustDamage; unsigned char want[80]; int n = HexToBytes(kAdjHex, want);
    if (memcmp(f, want, n) == 0 && f[0x56] == 0xC3) {
        unsigned char* copy = (unsigned char*)VirtualAlloc(nullptr, 0x60, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (copy) { memcpy(copy, f, 0x57); gAdjustOrig = (AdjustFn)copy; gAdjustHooked = PatchJump(A->adjustDamage, "4885d2745148895c2408574883ec20", (void*)&HookAdjustDamage, 15, nullptr); }
    } else Log(L"  AdjustDamage no es la esperada: no se toca");
    return gAdjustHooked;
}
static bool PatchTeams(bool& dmg, bool& perms, bool& srvCmd) {
    dmg = perms = srvCmd = false;
    if (!A->adjustDamage) return false;
    dmg = InstallAdjustDamage();
    bool s1 = PatchJump(A->leafStruct, "3991ccfdffff0f94c0c3cccccccc", (void*)&HookLeafStruct, 14, nullptr);
    bool s2 = PatchJump(A->leafChar, "3991ecfbffff0f94c0c3cccccccc", (void*)&HookLeafChar, 14, nullptr);
    perms = s1 && s2;
    srvCmd = A->execInline ? PatchServerConsole() : (A->execCmd != 0);
    return dmg && perms;
}

// ---------------- Community Fixes (1.7): encender y apagar torres elementales por grupos ----------------
// APrimalStructure_ElementTower (tabla virtual con una sola copia; las torres de Blueprint la comparten):
//   GetMultiUseEntries(this, PC, TArray<FMultiUseEntry>&) — juego 0x4207D0 (entrada 0x2EB2A60), servidor 0x48B080 (0x2A57520).
//     Solo da opciones si el PC tiene pawn y es del equipo de la torre y AShooterPlayerState::AllowTribeGroupPermission(PS,
//     STRUCTUREACTIVATE=0, torre) (juego 0x5D5300, servidor 0x639250; PS en PC+0x460 / +0x520). La opción 0x1775 es el interruptor
//     propio de la torre (bIsActivate, bit 2 del byte +0x1164 / +0x1224). Al final llama a la del padre.
//   TryMultiUse(this, PC, índice) — juego 0x4216C0 (entrada 0x2EB2F20), servidor 0x48BDC0 (0x2A579E0). 0x1775 invierte bIsActivate y
//     llama a ActivateParticles (NetMulticast fiable: lo aplica en todos). No comprueba permisos (el menú sí).
// Posición: AActor::RootComponent (+0x258 / +0x318) -> USceneComponent::ComponentToWorld (+0x120 / +0x1E0), Translation +0x10.
// FMultiUseEntry: 0x40 bytes; FString UseString en +0x08, UseIndex en +0x18.
// Lo que se añade (solo con Community Fixes activo): seis opciones junto al interruptor («Turn ON/OFF towers within 30/60/100 m»)
// que encienden o apagan las torres del mismo equipo a esa distancia en las que el jugador tiene permiso (rango de la tribu: activar
// estructuras), usando el propio interruptor de cada torre. Además el interruptor individual comprueba ese permiso en el servidor.
// 1.18 (PURE PvP): ServerRequestApplyIndex(this, const int&) — aplica la combinación de elementos de la tabla +0xA18/+0xAD8 (el tipo de daño)
//   si CanApplyIndex(this, const int&) lo permite (las estufas de esos elementos encendidas y al alcance de ESA torre); TowerApplyedCombIndex
//   (la combinación aplicada) en +0x9F8 / +0xAB8. Localizadas con el DevKit (UE4Editor-DNL.dll exporta los nombres) por su código.
struct TowerAddrs { DWORD gmueSlot, gmue, tmuSlot, tmu, allow, psOff, actBitOff, rootOff, locOff, applyIdx, canApply, appliedOff; };
static const TowerAddrs kTowerGame   = { 0x2EB2A60, 0x4207D0, 0x2EB2F20, 0x4216C0, 0x5D5300, 0x460, 0x1164, 0x258, 0x130, 0x42D690, 0x42D960, 0x9F8 };
static const TowerAddrs kTowerServer = { 0x2A57520, 0x48B080, 0x2A579E0, 0x48BDC0, 0x639250, 0x520, 0x1224, 0x318, 0x1F0, 0x497C80, 0x497EE0, 0xAB8 };
static const TowerAddrs* TA = nullptr;
static const int kTowerToggle = 0x1775, kTowerGroupBase = 0xCF30;   // 0xCF30..32 = encender 30/60/100 m; 0xCF33..35 = apagar
static const float kTowerRanges[3] = { 3000.f, 6000.f, 10000.f };
static const wchar_t* kTowerLabels[6] = { L"Turn ON towers within 30 m", L"Turn ON towers within 60 m", L"Turn ON towers within 100 m",
                                          L"Turn OFF towers within 30 m", L"Turn OFF towers within 60 m", L"Turn OFF towers within 100 m" };
// 1.18 (PURE PvP, petición del probador): en vez de 30/60/100 m, una sola distancia de 50 m (0xCF36 encender, 0xCF37 apagar) y
// «Copy this damage type to towers within 50 m» (0xCF38): pone la combinación de esta torre a las torres de la casa a 50 m en las que
// el jugador tiene permiso, solo en las que puedan usarla (sus estufas de esos elementos encendidas), como si se eligiera en cada una.
static const int kTowerPvPBase = 0xCF36; static const float kTowerPvPRange = 5000.f;
static const wchar_t* kTowerPvPLabels[3] = { L"Turn ON towers within 50 m", L"Turn OFF towers within 50 m", L"Copy this damage type to towers within 50 m" };
typedef void (*ApplyIdxFn)(void* tower, const int* idx); typedef bool (*CanApplyFn)(void* tower, const int* idx);
typedef uint64_t (*GmueFn)(void* self, void* pc, RawArray* entries);
typedef bool (*TmuFn)(void* self, void* pc, int index);
typedef bool (*AllowFn)(void* ps, int perm, void* onObject);
static GmueFn gGmueOrig = nullptr; static TmuFn gTmuOrig = nullptr;
static int gLevelActorsOff = -1;   // TArray<AActor*> Actors de ULevel (se busca la primera vez: el que contiene la torre)

static bool TowerAllowed(void* pc, void* tower) {
    void* ps = (void*)Q((char*)pc + TA->psOff);
    if (!ps) return false;
    if (*(int*)((char*)pc + A->teamOff) != *(int*)((char*)tower + A->teamOff)) return false;
    return ((AllowFn)(gBase + TA->allow))(ps, 0, tower);
}
static bool TowerLoc(void* actor, float out[3]) {
    char* root = (char*)Q((char*)actor + TA->rootOff);
    if (!root || !Readable(root + TA->locOff, 12)) return false;
    memcpy(out, root + TA->locOff, 12); return true;
}
static RawArray* LevelActors(void* tower) {
    char* level = (char*)Q((char*)tower + 0x20);   // Outer de un actor = su ULevel
    if (!level) return nullptr;
    if (gLevelActorsOff < 0) {
        for (int off = 0x28; off <= 0x200 && gLevelActorsOff < 0; off += 8) {
            RawArray* a = (RawArray*)(level + off);
            if (!Readable(a, 16) || !a->Data || a->Num <= 0 || a->Num > a->Max || a->Max > 2000000 || !Readable(a->Data, (size_t)a->Num * 8)) continue;
            for (int i = 0; i < a->Num; ++i) if (((void**)a->Data)[i] == tower) { gLevelActorsOff = off; break; }
        }
        Log(gLevelActorsOff >= 0 ? L"torres: lista de actores del nivel en +0x%X" : L"torres: no se encontró la lista de actores del nivel (%d)", gLevelActorsOff);
        if (gLevelActorsOff < 0) { gLevelActorsOff = -2; return nullptr; }
    }
    if (gLevelActorsOff < 0) return nullptr;
    return (RawArray*)(level + gLevelActorsOff);
}
static void TowerGroup(void* tower, void* pc, bool on, float range) {
    float c[3]; if (!TowerLoc(tower, c)) return;
    RawArray* acts = LevelActors(tower); if (!acts) return;
    uint64_t vt = Q(tower); int team = *(int*)((char*)tower + A->teamOff);
    int changed = 0, seen = 0, denied = 0;
    for (int i = 0; i < acts->Num; ++i) {
        char* a = ((char**)acts->Data)[i];
        if (!a || Q(a) != vt || *(int*)(a + A->teamOff) != team) continue;
        if (*(uint32_t*)(a + 8) & 0x20000000) continue;   // RF_PendingKill
        float p[3]; if (!TowerLoc(a, p)) continue;
        float dx = p[0] - c[0], dy = p[1] - c[1], dz = p[2] - c[2];
        if (dx * dx + dy * dy + dz * dz > range * range) continue;
        ++seen;
        if (!TowerAllowed(pc, a)) { ++denied; continue; }
        bool isOn = (*(unsigned char*)(a + TA->actBitOff) & 2) != 0;
        if (isOn != on) { gTmuOrig(a, pc, kTowerToggle); ++changed; }
    }
    Log(L"torres: %s a %.0f m: %d torres, %d cambiadas, %d sin permiso", on ? L"encender" : L"apagar", range / 100.f, seen, changed, denied);
}
static void TowerCopyType(void* tower, void* pc, float range) {
    int idx = *(int*)((char*)tower + TA->appliedOff); if (idx <= 0) { Log(L"torres: esta torre no tiene tipo de daño elegido"); return; }
    float c[3]; if (!TowerLoc(tower, c)) return;
    RawArray* acts = LevelActors(tower); if (!acts) return;
    uint64_t vt = Q(tower); int team = *(int*)((char*)tower + A->teamOff);
    int seen = 0, changed = 0, same = 0, noStove = 0, denied = 0;
    for (int i = 0; i < acts->Num; ++i) {
        char* a = ((char**)acts->Data)[i];
        if (!a || a == (char*)tower || Q(a) != vt || *(int*)(a + A->teamOff) != team) continue;
        if (*(uint32_t*)(a + 8) & 0x20000000) continue;
        float p[3]; if (!TowerLoc(a, p)) continue;
        float dx = p[0] - c[0], dy = p[1] - c[1], dz = p[2] - c[2];
        if (dx * dx + dy * dy + dz * dz > range * range) continue;
        ++seen;
        if (!TowerAllowed(pc, a)) { ++denied; continue; }
        if (*(int*)(a + TA->appliedOff) == idx) { ++same; continue; }
        // 1.25: la lista de estufas al alcance solo se rehace de vez en cuando y en las torres de una plataforma quedaba anticuada
        ((void (*)(void*))(gBase + ((A == &kGame) ? 0x425E80 : 0x490710)))(a);
        if (!((CanApplyFn)(gBase + TA->canApply))(a, &idx)) { ++noStove; continue; }
        ((ApplyIdxFn)(gBase + TA->applyIdx))(a, &idx); ++changed;
    }
    Log(L"torres: copiar tipo de daño %d a %.0f m: %d torres, %d cambiadas, %d ya iguales, %d sin estufas, %d sin permiso", idx, range / 100.f, seen, changed, same, noStove, denied);
}
static bool HookTowerTmu(void* self, void* pc, int index) {
    __try {
        if ((gCFActive || gPvPActive) && index == kTowerToggle && pc && *(unsigned char*)((char*)self + A->roleOff) == 3 && !TowerAllowed(pc, self)) return false;
        if (gPvPActive && index >= kTowerPvPBase && index < kTowerPvPBase + 3) {
            if (*(unsigned char*)((char*)self + A->roleOff) != 3) return true;
            if (pc && TowerAllowed(pc, self)) {
                int k = index - kTowerPvPBase;
                if (k < 2) TowerGroup(self, pc, k == 0, kTowerPvPRange); else TowerCopyType(self, pc, kTowerPvPRange);
            }
            return true;
        }
        if (index >= kTowerGroupBase && index < kTowerGroupBase + 6) {
            if (*(unsigned char*)((char*)self + A->roleOff) != 3) return true;   // solo con autoridad (servidor o anfitrión)
            if (pc && TowerAllowed(pc, self)) { int k = index - kTowerGroupBase; TowerGroup(self, pc, k < 3, kTowerRanges[k % 3]); }
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"torres: error en TryMultiUse"); return false; }
    return gTmuOrig(self, pc, index);
}
static void AddTowerEntries(void* self, RawArray* entries);
static uint64_t HookTowerGmue(void* self, void* pc, RawArray* entries) {
    uint64_t r = gGmueOrig(self, pc, entries);
    __try { if (gCFActive || gPvPActive) AddTowerEntries(self, entries); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"torres: error al añadir las opciones del menú"); }
    return r;
}
static void AddTowerEntries(void* self, RawArray* entries) {
    {
        // con PURE PvP: 50 m y copiar el tipo de daño (solo si esta torre tiene uno); sin él, las seis de Community Fixes
        const wchar_t* const* labels = gPvPActive ? kTowerPvPLabels : kTowerLabels;
        int count = gPvPActive ? ((*(int*)((char*)self + TA->appliedOff) > 0) ? 3 : 2) : 6, base = gPvPActive ? kTowerPvPBase : kTowerGroupBase;
        if (!entries || entries->Num <= 0) return;
        int src = -1;
        for (int i = 0; i < entries->Num; ++i) if (*(int*)(entries->Data + i * 0x40 + 0x18) == kTowerToggle) { src = i; break; }
        if (src < 0) return;
        void* gmalloc = (void*)Q(gBase + A->gMalloc); if (!gmalloc) return;
        ReallocFn realloc_ = (ReallocFn)(*(void***)gmalloc)[0x20 / 8];
        int need = entries->Num + count;
        if (need > entries->Max) {
            char* block = (char*)realloc_(gmalloc, entries->Data, (size_t)need * 0x40, 0);
            if (!block) return;
            entries->Data = block; entries->Max = need;
        }
        for (int k = 0; k < count; ++k) {
            char* e = entries->Data + (size_t)entries->Num * 0x40;
            memcpy(e, entries->Data + (size_t)src * 0x40, 0x40);
            memset(e + 0x28, 0, 0x10);
            int len = (int)wcslen(labels[k]) + 1;
            wchar_t* s = (wchar_t*)realloc_(gmalloc, nullptr, (size_t)len * 2, 0);
            if (!s) return;
            memcpy(s, labels[k], (size_t)len * 2);
            FStr* fs = (FStr*)(e + 8); fs->Data = s; fs->Num = len; fs->Max = len;
            *(int*)(e + 0x18) = base + k;
            entries->Num++;
        }
    }
}
static bool PatchVSlot(DWORD slotRva, DWORD fnRva, void* hook, void** orig) {
    uint64_t* slot = (uint64_t*)(gBase + slotRva);
    if (*slot != (uint64_t)(gBase + fnRva)) { Log(L"torres: la entrada %X no apunta a %X: no se toca", slotRva, fnRva); return false; }
    *orig = (void*)(gBase + fnRva);
    DWORD old; if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) return false;
    *slot = (uint64_t)hook;
    VirtualProtect(slot, 8, old, &old);
    return true;
}
static bool PatchTowerGroups() {
    TA = (A == &kGame) ? &kTowerGame : &kTowerServer;
    if (!TA->rootOff) return false;
    bool t = PatchVSlot(TA->tmuSlot, TA->tmu, (void*)&HookTowerTmu, (void**)&gTmuOrig);
    bool g = PatchVSlot(TA->gmueSlot, TA->gmue, (void*)&HookTowerGmue, (void**)&gGmueOrig);
    return t && g;
}

// ---------------- 1.14: PURE PvP — Spell Generator y Magic Ammo Hub solo para su casa ----------------
// El juego deja que cualquier jugador los encienda o apague (opción 0x258 del contenedor) y cambie el alcance (0x1773 en
// PrimalStructureContainer_stove, 0x138C en PrimalStructureItemContainerClip): TryMultiUse no comprueba el equipo. Se exige lo mismo que
// en las torres (misma casa y permiso de rango para activar estructuras); a los demás tampoco se les muestran esas opciones.
static TmuFn gStTmu[2]; static GmueFn gStGmue[2]; static volatile LONG gStLogs = 0;
static bool StationOption(int i) { return i == 0x258 || i == 0x1773 || i == 0x138C; }
static bool StationForeign(void* self, void* pc) { return pc && self && TA && *(int*)((char*)self + A->teamOff) >= 50000 && !TowerAllowed(pc, self); }
template <int K> static bool HookStationTmu(void* self, void* pc, int index) {
    __try {
        if (gPvPActive && StationOption(index) && StationForeign(self, pc)) {
            if (InterlockedIncrement(&gStLogs) <= 50) Log(L"%s: opción 0x%X rechazada, el jugador no es de la casa", K ? L"Magic Ammo Hub" : L"Spell Generator", index);
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"Hub/Generador: error en TryMultiUse"); }
    return gStTmu[K](self, pc, index);
}
template <int K> static uint64_t HookStationGmue(void* self, void* pc, RawArray* e) {
    uint64_t r = gStGmue[K](self, pc, e);
    __try {
        if (gPvPActive && e && e->Data && e->Num > 0 && StationForeign(self, pc))
            for (int i = 0; i < e->Num; ) {
                char* x = e->Data + (size_t)i * 0x40;
                if (StationOption(*(int*)(x + 0x18))) { memmove(x, x + 0x40, (size_t)(e->Num - i - 1) * 0x40); e->Num--; } else ++i;
            }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"Hub/Generador: error en el menú"); }
    return r;
}
static bool PatchStationUse() {
    const bool g = (A == &kGame);
    bool a = PatchVSlot(g ? 0x2E92B48 : 0x2A376D8, g ? 0x39B930 : 0x4009B0, (void*)&HookStationTmu<0>, (void**)&gStTmu[0]);
    bool b = PatchVSlot(g ? 0x2E92688 : 0x2A37218, g ? 0x39B4C0 : 0x400590, (void*)&HookStationGmue<0>, (void**)&gStGmue[0]);
    bool c = PatchVSlot(g ? 0x2E99B80 : 0x2A3E820, g ? 0x3BCC60 : 0x4232B0, (void*)&HookStationTmu<1>, (void**)&gStTmu[1]);
    bool d = PatchVSlot(g ? 0x2E996C0 : 0x2A3E360, g ? 0x3BC8B0 : 0x422FB0, (void*)&HookStationGmue<1>, (void**)&gStGmue[1]);
    return a && b && c && d;
}

// ---------------- Diagnóstico (solo con el fichero DNLModLoader.profile junto al ejecutable) ----------------
// Cuenta las llamadas a AActor::ProcessEvent (eventos de Blueprint, RPC, OnRep, Tick de Blueprint...) por función y por clase del
// actor, y cada 2 s escribe en el registro las que más se repiten. Sirve para saber qué se dispara cuando baja el FPS.
// AActor::ProcessEvent: juego 0x1475580, servidor 0x138C330 (entrada 0x1C8 de la tabla virtual; prólogo de 20 bytes sin RIP).
// Nombres: GNames (juego 0x3330830, servidor 0x2E99078) -> bloque de 128 trozos -> trozo[i/16384][i%16384] -> FNameEntry
// (Index en +0, bit 0 = ancho; texto en +0x10). FName de un UObject en +0x18, Outer en +0x20, clase en +0x10.
struct ProfAddrs { DWORD procEvent, gnames; };
static const ProfAddrs kProfGame = { 0x1475580, 0x3330830 }, kProfServer = { 0x138C330, 0x2E99078 };
typedef void (*ProcEventFn)(void* self, void* func, void* params);
static ProcEventFn gProcEventOrig = nullptr;
struct ProfSlot { void* volatile key; volatile LONG n; };
static const int kProfSlots = 8192;
static ProfSlot gProfFunc[kProfSlots], gProfClass[kProfSlots];
static volatile LONG gProfTotal = 0;
static void ProfCount(ProfSlot* t, void* key) {
    uint32_t h = (uint32_t)(((uintptr_t)key >> 4) * 2654435761u) & (kProfSlots - 1);
    for (int i = 0; i < 64; ++i, h = (h + 1) & (kProfSlots - 1)) {
        void* k = t[h].key;
        if (k == key) { InterlockedIncrement(&t[h].n); return; }
        if (!k && InterlockedCompareExchangePointer((PVOID volatile*)&t[h].key, key, nullptr) == nullptr) { InterlockedIncrement(&t[h].n); return; }
        if (t[h].key == key) { InterlockedIncrement(&t[h].n); return; }
    }
}
// Community Fixes (1.7): las torres de rayo dañan a la criatura ~180 veces por segundo y cada golpe crea un número de daño flotante
// (ShooterPlayerController.ClientAddFloatingDamageText) y un efecto de impacto (PrimalCharacter.PlayHitEffectPoint, ~330 sistemas de
// partículas por segundo): el FPS bajaba a un tercio (medido con el diagnóstico, 5-dic-2026). Solo se limita lo visual: como mucho
// 20 números por segundo en total y un efecto de impacto cada 0,1 s por personaje. El daño no cambia. (Limitar también el
// SetLineTrace repetido de la torre se probó y no ganaba FPS: quitado.)
static bool gProfiling = false;
static ProfSlot gFuncKind[kProfSlots];   // n: 1 = otra, 2 = número de daño, 3 = efecto de impacto, 5 = fin de partícula del pool
static bool ObjName(void* obj, wchar_t* out, int max);
static void LogPoolFx(const wchar_t* period);
static int FuncKind(void* func) {
    uint32_t h = (uint32_t)(((uintptr_t)func >> 4) * 2654435761u) & (kProfSlots - 1);
    for (int i = 0; i < 64; ++i, h = (h + 1) & (kProfSlots - 1)) {
        void* k = gFuncKind[h].key;
        if (k == func) return gFuncKind[h].n ? gFuncKind[h].n : 1;
        if (!k) {
            wchar_t nm[96]; int kind = 1;
            if (ObjName(func, nm, 96)) {
                if (wcscmp(nm, L"ClientAddFloatingDamageText") == 0) kind = 2;
                else if (wcscmp(nm, L"PlayHitEffectPoint") == 0) kind = 3;
                else if (wcscmp(nm, L"PooledParticleSystemFinished") == 0) kind = 5;   // solo para el diagnóstico
                else if (wcscmp(nm, L"EnchantedGardenTimer") == 0) kind = 6;           // 1.25: cubos de Enchanted Garden
            }
            if (InterlockedCompareExchangePointer((PVOID volatile*)&gFuncKind[h].key, func, nullptr) == nullptr) { gFuncKind[h].n = kind; return kind; }
            if (gFuncKind[h].key == func) return kind;
        }
    }
    return 1;
}
static ULONGLONG gDmgTextWindow = 0; static volatile LONG gDmgTextCount = 0; static volatile LONG gThrottled = 0;
struct HitSlot { void* who; ULONGLONG at; };
static HitSlot gHitLast[1024];
static bool ThrottleEvent(void* self, int kind, void*) {
    ULONGLONG now = GetTickCount64();
    if (kind == 2) {
        if (now - gDmgTextWindow >= 1000) { gDmgTextWindow = now; gDmgTextCount = 0; }
        return InterlockedIncrement(&gDmgTextCount) > 20;
    }
    HitSlot& s = gHitLast[((uintptr_t)self >> 4) & 1023];
    if (s.who == self && now - s.at < 100) return true;
    s.who = self; s.at = now; return false;
}
// Diagnóstico: plantilla (UParticleSystem) de cada componente de partículas del pool que termina. El offset de Template en
// UParticleSystemComponent se busca la primera vez (el primer puntero a un objeto de clase «ParticleSystem»).
static ProfSlot gProfTemplate[kProfSlots];
static int gTemplateOff = -1;
static void CountPooledTemplate(void* psc) {
    __try {
        if (!psc) return;
        if (gTemplateOff < 0) {
            for (int off = 0x80; off < 0x900 && gTemplateOff < 0; off += 8) {
                void* p = (void*)Q((char*)psc + off); if (!p || !Readable(p, 0x28)) continue;
                void* cls = (void*)Q((char*)p + 0x10); wchar_t nm[64];
                if (cls && ObjName(cls, nm, 64) && wcscmp(nm, L"ParticleSystem") == 0) { gTemplateOff = off; Log(L"diagnóstico: Template en +0x%X", off); }
            }
            if (gTemplateOff < 0) return;
        }
        ProfCount(gProfTemplate, (void*)Q((char*)psc + gTemplateOff));
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// ---------------- 1.25: Enchanted Garden (PURE PvP) — reparto en cadena ----------------
// En el mod original cada cubo, cada 3 s (EnchantedGardenTimer), sumaba 1 abono a una parcela y lo restaba del cubo SIN mirar si la parcela lo había
// aceptado: con la parcela llena, el abono desaparecía. Además no había traspaso entre cubos. En quien manda (servidor o partida alojada) esta
// función sustituye a ese reparto: Small -> Medium -> Large -> Huge (Essence of Life), y lo que sobra, a parcelas al azar de la misma casa a 100 m.
// Nunca se resta nada que el destino no haya recibido. Sin este cargador sigue funcionando el reparto original.
// 1.26 (informe del 22-dic): la fabricación automática del juego solo avanza mientras el inventario «late» (el cubo activo y con jugadores cerca), y
// en ese hueco se quedaba parada, tardaba de más o gastaba sin orden. Ahora la lleva también el cargador, en quien manda, en los cubos cuyo inventario
// trae bCheckForAutoCraftBlueprints = False (mod v2.1): lee la receta y el tiempo del plano automático de cada cubo, espera ese tiempo
// (dividido por CraftingItemSpeed, el FertilizerCraftingSpeed del mod) mientras estén los materiales, y entonces añade 1 abono y quita justo los
// materiales. No depende de que haya jugadores cerca.
// 1.27 (informe del 22-dic): sin la fabricación del juego no hay barra. Ahora fabrica el juego (el cargador activa bCheckForAutoCraftBlueprints en cada
// cubo) y el cargador solo cuenta el tiempo cuando el juego no lo hace: sin nada en la cola del plano, o con la cola vencida hace más de 15 s (el
// inventario no late). Lo ya esperado se le descuenta al juego cuando toma el relevo (NextCraftCompletionTime). Reparto: si hay un cubo del nivel siguiente al alcance, el abono sube (hasta 50 en él) y lo
// demás se queda; solo el último cubo de la cadena alimenta parcelas. Sin destino, el abono se queda en el cubo.
static const wchar_t* const kGardenBin[4] = { L"DAL_CompostBin_EnchantedSmall_C", L"DAL_CompostBin_EnchantedMedium_C", L"DAL_CompostBin_Enchanted_C", L"DAL_CompostBin_Enchanted_Huge_C" };
static const wchar_t* const kGardenDir[4] = { L"GSmallCompost/DAL_CompostBin_EnchantedSmall", L"GMediumCompost/DAL_CompostBin_EnchantedMedium", L"GLargeCompost/DAL_CompostBin_Enchanted", L"GHugeCompost/DAL_CompostBin_Enchanted_Huge" };
static const wchar_t* const kGardenFert[4] = { L"Small", L"Medium", L"Large", L"Huge" };
static const int kGardenPlotMax[4] = { 5, 3, 2, 1 };   // unidades de cada abono que se dejan en una parcela
static const int kGardenFeed = 50;                      // unidades que se guardan en el cubo siguiente
static const wchar_t* const kGardenAuto[4] = { L"GSmallCompost/DAL_PrimalItemConsumable_Fertilizer_Small_AutoCraft", L"GMediumCompost/DAL_PrimalItemConsumable_Fertilizer_Medium_Autocraft",
    L"GLargeCompost/DAL_PrimalItemConsumable_Fertilizer_Large_AutoCraft", L"GHugeCompost/DAL_PrimalItemConsumable_Fertilizer_Huge_AutoCraft" };
static int gGReqs = -1, gGTime = -1, gGSpeed = -1, gGAutoB = -1, gGQueue = -1, gGNext = -1; static unsigned char gGAutoM = 0;
static const float kGardenRange = 10000.f;
static int gGInv = -1, gGItems = -1; static char *gGPlot = nullptr, *gGVisual = nullptr, *gGQty = nullptr, *gGInc = nullptr, *gGMax = nullptr;
static bool gGardenInit = false, gGardenOk = false; static volatile LONG gGardenLogs = 0;
static void CallFn(void* obj, void* fn, void* params) { ((ProcEventFn)(*(void***)obj)[0x1C8 / 8])(obj, fn, params); }
static bool ParamAt(const wchar_t* fn, const wchar_t* name, int off) {
    wchar_t p[200]; swprintf_s(p, L"/Script/DNL.PrimalInventoryComponent:%s.%s", fn, name); char* o = LoadObj(p);
    const int v = o && gPropOffPos >= 0 && Readable(o + gPropOffPos, 4) ? *(int*)(o + gPropOffPos) : -1;
    if (v != off) Log(L"jardín: %s.%s en +%d (se esperaba +%d)", fn, name, v, off);
    return v == off;
}
static bool GardenInit() {
    if (gGardenInit) return gGardenOk;
    if (gPropOffPos < 0) return false;   // aún sin desplazamientos: se reintenta
    gGardenInit = true;
    char* a = FindProp(L"PrimalStructureItemContainer", L"MyInventoryComponent"); char* b = FindProp(L"PrimalInventoryComponent", L"InventoryItems");
    if (a) gGInv = *(int*)(a + gPropOffPos); if (b) gGItems = *(int*)(b + gPropOffPos);
    gGPlot = LoadObj(L"/Script/DNL.PrimalStructureItemContainer_CropPlot"); gGVisual = LoadObj(L"/Script/DNL.PrimalStructureItemContainer_CropPlot_VisualItems");
    gGQty = LoadObj(L"/Script/DNL.PrimalInventoryComponent:GetItemTemplateQuantity");
    gGInc = LoadObj(L"/Script/DNL.PrimalInventoryComponent:BPIncrementItemTemplateQuantity");
    gGMax = LoadObj(L"/Script/DNL.PrimalInventoryComponent:GetMaxInventoryItems");
    gGardenOk = gGInv > 0 && gGItems > 0 && gGPlot && gGQty && gGInc && gGMax && ParamAt(L"GetItemTemplateQuantity", L"ReturnValue", 20) &&
        ParamAt(L"BPIncrementItemTemplateQuantity", L"amount", 8) && ParamAt(L"BPIncrementItemTemplateQuantity", L"bReplicateToClient", 12) &&
        ParamAt(L"BPIncrementItemTemplateQuantity", L"bIsBlueprint", 13) && ParamAt(L"BPIncrementItemTemplateQuantity", L"bRequireExactClassMatch", 14) &&
        ParamAt(L"BPIncrementItemTemplateQuantity", L"UseSpecificItem", 24) && ParamAt(L"BPIncrementItemTemplateQuantity", L"bDontExceedMaxItems", 32) &&
        ParamAt(L"BPIncrementItemTemplateQuantity", L"ReturnValue", 36) && ParamAt(L"GetMaxInventoryItems", L"ReturnValue", 4);
    char* rq = FindProp(L"PrimalItem", L"BaseCraftingResourceRequirements"); char* tm = FindProp(L"PrimalItem", L"BlueprintTimeToCraft");
    char* sp = FindProp(L"PrimalInventoryComponent", L"CraftingItemSpeed");
    char* cq = FindProp(L"PrimalItem", L"CraftQueue"); char* nx = FindProp(L"PrimalItem", L"NextCraftCompletionTime");
    if (cq && nx) { gGQueue = *(int*)(cq + gPropOffPos); gGNext = *(int*)(nx + gPropOffPos); }
    Log(L"jardín: cola de fabricación del juego: CraftQueue +0x%X, NextCraftCompletionTime +0x%X", gGQueue, gGNext);
    if (rq && tm && sp && BoolBit(L"PrimalInventoryComponent", L"bCheckForAutoCraftBlueprints", gGAutoB, gGAutoM)) {
        gGReqs = *(int*)(rq + gPropOffPos); gGTime = *(int*)(tm + gPropOffPos); gGSpeed = *(int*)(sp + gPropOffPos); } else gGAutoB = -1;
    Log(L"jardín: fabricación del cargador %s (receta +0x%X, tiempo +0x%X, velocidad +0x%X, bit +0x%X/%02X)", gGAutoB > 0 ? L"disponible" : L"NO disponible", gGReqs, gGTime, gGSpeed, gGAutoB, gGAutoM);
    Log(L"jardín: reparto en cadena %s (inventario +0x%X, objetos +0x%X)", gGardenOk ? L"activo" : L"NO disponible: sigue el del mod original", gGInv, gGItems);
    return gGardenOk;
}
static int GQty(char* inv, char* cls, bool exact = true) {
    struct { char* cls; void* ignore; bool noBp, craft, exact; char pad; int ret; } p = { cls, nullptr, true, false, exact, 0, 0 };
    static_assert(offsetof(decltype(p), ret) == 20, "parámetros"); CallFn(inv, gGQty, &p); return p.ret;
}
static void GInc(char* inv, char* cls, int n, bool exact = true) {
    // 1.27: en la 1.26 faltaban UseSpecificItem y bDontExceedMaxItems (firma real en los dos ejecutables): la comprobación fallaba y el jardín no arrancaba.
    struct { char* cls; int n; bool rep, bp, exact, craft, use, ark; char* item; bool dontExceed; int ret; } p = { cls, n, true, false, exact, false, false, false, nullptr, false, 0 };
    static_assert(offsetof(decltype(p), exact) == 14 && offsetof(decltype(p), item) == 24 && offsetof(decltype(p), dontExceed) == 32 && offsetof(decltype(p), ret) == 36, "parámetros");
    CallFn(inv, gGInc, &p);
}
static bool GRoom(char* inv) { struct { bool x; char pad[3]; int ret; } p = {}; CallFn(inv, gGMax, &p); return ((RawArray*)(inv + gGItems))->Num < p.ret; }
static int GMove(char* from, char* to, char* cls, int n) {   // devuelve lo que ha llegado de verdad
    const int had = GQty(from, cls); if (n > had) n = had; if (n <= 0) return 0;
    const int b = GQty(to, cls); if (b <= 0 && !GRoom(to)) return 0;
    GInc(to, cls, n);
    int got = GQty(to, cls) - b; if (got <= 0) return 0; if (got > n) got = n;
    GInc(from, cls, -got);
    if (GQty(from, cls) != had - got && InterlockedIncrement(&gGardenLogs) <= 40) Log(L"jardín: el cubo tenía %d, se movieron %d y quedan %d", had, got, GQty(from, cls));
    return got;
}
struct GNode { char* actor; char* inv; int team; float p[3]; };
static GNode gGBins[4][256], gGPlots[4096]; static int gGBinN[4], gGPlotN;
static ProfSlot gGKind[4096];   // clase -> 1 = otra, 2..5 = cubo, 6 = parcela
static int GardenKind(char* a) {
    void* c = *(void**)(a + 0x10); if (!c) return 1;
    uint32_t h = (uint32_t)(((uintptr_t)c >> 4) * 2654435761u) & 4095;
    for (int i = 0; i < 64; ++i, h = (h + 1) & 4095) {
        if (gGKind[h].key == c) return gGKind[h].n;
        if (gGKind[h].key) continue;
        int k = 1; wchar_t nm[96] = L"";
        if (ObjName(c, nm, 96)) for (int t = 0; t < 4; ++t) if (wcscmp(nm, kGardenBin[t]) == 0) k = 2 + t;
        if (k == 1 && IsA(a, gGPlot) && !(gGVisual && IsA(a, gGVisual))) {
            k = 6; uint64_t q = (uint64_t)c;
            for (int d = 0; q && d < 12; ++d, q = Q((void*)(q + 0x30))) if (ObjName((void*)q, nm, 96) && wcsstr(nm, L"WaterTank")) k = 1;
        }
        gGKind[h].key = c; gGKind[h].n = k; return k;
    }
    return 1;
}
static bool GNear(const GNode& a, const GNode& b) {
    const float x = a.p[0] - b.p[0], y = a.p[1] - b.p[1], z = a.p[2] - b.p[2];
    return a.team == b.team && x * x + y * y + z * z <= kGardenRange * kGardenRange;
}
static void GardenFx(int tier, GNode& bin, float (*to)[3], int n) {   // las bolas de luz del mod original
    wchar_t path[260]; const wchar_t* nm = wcsrchr(kGardenDir[tier], L'/') + 1;
    swprintf_s(path, L"/Game/Mods/-441087602/%s.%s_C:MC_MoveFerts", kGardenDir[tier], nm);
    char* fn = gGLoad(path); if (!fn) { static bool once = false; if (!once) { once = true; Log(L"jardín: sin MC_MoveFerts (solo afecta al efecto visual)"); } return; }
    struct { float a[3], b[3]; void* data; int num, max; } p = { { bin.p[0], bin.p[1], bin.p[2] }, { 0, 0, 0 }, to, n, n };
    static_assert(offsetof(decltype(p), data) == 24, "parámetros"); CallFn(bin.actor, fn, &p);
}
struct GReq { float n; int pad; char* cls; bool exact; char pad2[7]; }; static_assert(sizeof(GReq) == 0x18, "requisito");
struct GProg { char* actor; char* inv; double ms; ULONGLONG seen; double next; ULONGLONG due; };
static GProg gGProg[1024];
static GProg* GardenProg(const GNode& b, ULONGLONG now) {
    unsigned h = (unsigned)(((uintptr_t)b.actor >> 4) * 2654435761u) & 1023; GProg* old = nullptr;
    for (int i = 0; i < 64; ++i) {
        GProg& p = gGProg[(h + i) & 1023];
        if (p.actor == b.actor) { if (p.inv != b.inv || now - p.seen > 60000) { p.ms = 0; p.next = 0; } p.inv = b.inv; return &p; }
        if (!old && (!p.actor || now - p.seen > 60000)) old = &p;
        if (!p.actor) break;
    }
    if (old) { old->actor = b.actor; old->inv = b.inv; old->ms = 0; old->next = 0; }
    return old;
}
static int GardenHave(GNode& bin, GReq* r, int n) {   // cuántas veces alcanza
    int best = 1 << 20;
    for (int i = 0; i < n; ++i) { const int need = (int)(r[i].n + 0.5f); if (need <= 0 || !r[i].cls) continue; best = min(best, GQty(bin.inv, r[i].cls, r[i].exact) / need); }
    return best == 1 << 20 ? 0 : best;
}
// true = el juego está fabricando en este cubo y no hay que hacer nada
static bool GardenNative(GNode& bin, char* planCls, GProg* p, double need, ULONGLONG now) {
    if (gGQueue <= 0 || gGNext <= 0) return false;
    RawArray* items = (RawArray*)(bin.inv + gGItems); char* plan = nullptr;
    for (int i = 0; i < items->Num && i < 1000 && !plan; ++i) { char* it = ((char**)items->Data)[i]; if (it && *(char**)(it + 0x10) == planCls) plan = it; }
    if (!plan) return false;
    if (!(bin.inv[gGAutoB] & gGAutoM)) bin.inv[gGAutoB] |= gGAutoM;   // mod v2.1: venía apagada; el juego la mira en cuanto cambia algún objeto
    if (!*(uint16_t*)(plan + gGQueue)) { p->next = 0; return false; }
    double& next = *(double*)(plan + gGNext);
    if (next != p->next) {   // acaba de empezar una unidad
        const double done = p->ms < need ? p->ms : need; if (done > 0) next -= done / 1000.0;
        p->next = next; p->due = now + (ULONGLONG)(need - done); p->ms = 0;
    }
    return now <= p->due + 15000;
}
static int GardenCraft(int t, GNode& bin, char* fert, ULONGLONG now, double dt) {
    if (gGAutoB <= 0) return 0;
    wchar_t path[260]; const wchar_t* nm = wcsrchr(kGardenAuto[t], L'/') + 1; swprintf_s(path, L"/Game/Mods/-441087602/%s.Default__%s_C", kGardenAuto[t], nm);
    char* cdo = gGLoad(path); if (!cdo) { static bool once = false; if (!once) { once = true; Log(L"jardín: falta %s", path); } return 0; }
    RawArray* rq = (RawArray*)(cdo + gGReqs); if (rq->Num <= 0 || rq->Num > 16 || !rq->Data) return 0;
    GReq* r = (GReq*)rq->Data; const double base = *(float*)(cdo + gGTime), sp = *(float*)(bin.inv + gGSpeed);
    const double need = max(base > 0 ? base : 60.0, 1.0) * 1000.0 / (sp > 0 && sp < 1e7 ? sp : 1.0);
    GProg* p = GardenProg(bin, now); if (!p) return 0;
    p->seen = now; if (GardenNative(bin, *(char**)(cdo + 0x10), p, need, now)) return 0;
    int have = GardenHave(bin, r, rq->Num);
    if (have <= 0) { p->ms = 0; return 0; }
    p->ms += dt; int made = 0;
    while (p->ms >= need && have > 0 && made < 200) {
        const int before = GQty(bin.inv, fert); if (!GRoom(bin.inv)) { p->ms = need; break; }   // lleno: espera sin gastar nada
        GInc(bin.inv, fert, 1); if (GQty(bin.inv, fert) <= before) { p->ms = need; break; }
        for (int i = 0; i < rq->Num; ++i) {
            const int k = (int)(r[i].n + 0.5f); if (k <= 0 || !r[i].cls) continue;
            const int q = GQty(bin.inv, r[i].cls, r[i].exact); GInc(bin.inv, r[i].cls, -k, r[i].exact);
            const int after = GQty(bin.inv, r[i].cls, r[i].exact);
            if (after != q - k && InterlockedIncrement(&gGardenLogs) <= 60) Log(L"jardín: el material %d del cubo %s pasó de %d a %d (se esperaba -%d)", i, kGardenFert[t], q, after, k);
        }
        p->ms -= need; ++made; --have;
    }
    if (!have) p->ms = 0;
    return made;
}
static void GardenPass(char* any, RawArray* acts = nullptr, double dt = 0) {
    if (!acts) acts = LevelActors(any); if (!acts) return;
    const ULONGLONG now = GetTickCount64();
    gGPlotN = 0; for (int& n : gGBinN) n = 0;
    static int passes = 0; if (++passes % 200 == 0) memset(gGKind, 0, sizeof gGKind);   // cada 10 min: por si una clase se descargó
    for (int i = 0; i < acts->Num; ++i) {
        char* a = ((char**)acts->Data)[i]; if (!a || (*(uint32_t*)(a + 8) & 0x20000000)) continue;
        const int team = *(int*)(a + A->teamOff); if (team < 50000) continue;
        const int k = GardenKind(a); if (k < 2 || *(unsigned char*)(a + A->roleOff) != 3) continue;
        GNode n; n.actor = a; n.team = team; n.inv = *(char**)(a + gGInv); if (!n.inv || !TowerLoc(a, n.p)) continue;
        if (k == 6) { if (gGPlotN < 4096) gGPlots[gGPlotN++] = n; } else if (gGBinN[k - 2] < 256) gGBins[k - 2][gGBinN[k - 2]++] = n;
    }
    int up = 0, plots = 0, made = 0;
    for (int t = 0; t < 4; ++t) {
        if (!gGBinN[t]) continue;
        wchar_t path[260]; swprintf_s(path, L"/Game/Mods/DarkAndLight/PrimalEarth/CoreBlueprints/Items/Consumables/DAL_PrimalItemConsumable_Fertilizer_%s.DAL_PrimalItemConsumable_Fertilizer_%s_C", kGardenFert[t], kGardenFert[t]);
        char* fert = gGLoad(path); if (!fert) continue;
        for (int i = 0; i < gGBinN[t]; ++i) {
            GNode& bin = gGBins[t][i]; made += GardenCraft(t, bin, fert, now, dt);
            int left = GQty(bin.inv, fert); if (left <= 0) continue;
            float to[16][3]; int nTo = 0; bool higher = false;
            if (t < 3 && gGBinN[t + 1]) {
                const int m = gGBinN[t + 1], r = rand() % m;
                for (int j = 0; j < m && left > 0; ++j) {
                    GNode& next = gGBins[t + 1][(r + j) % m]; if (!GNear(bin, next)) continue;
                    higher = true; const int need = kGardenFeed - GQty(next.inv, fert); if (need <= 0) continue;
                    const int got = GMove(bin.inv, next.inv, fert, need < left ? need : left); left -= got; up += got;
                    if (got && nTo < 16) memcpy(to[nTo++], next.p, 12);
                }
            }
            for (int u = t + 2; u < 4 && !higher; ++u) for (int j = 0; j < gGBinN[u] && !higher; ++j) higher = GNear(bin, gGBins[u][j]);   // falta un cubo intermedio
            if (gGPlotN && !higher) {
                const int r = (rand() * 32768 + rand()) % gGPlotN; int tries = 0;
                for (int j = 0; j < gGPlotN && left > 0 && tries < 24; ++j) {
                    GNode& plot = gGPlots[(r + j) % gGPlotN]; if (!GNear(bin, plot)) continue;
                    ++tries; if (GQty(plot.inv, fert) >= kGardenPlotMax[t]) continue;
                    const int got = GMove(bin.inv, plot.inv, fert, 1); left -= got; plots += got;
                    if (got && nTo < 16) memcpy(to[nTo++], plot.p, 12);
                }
            }
            if (nTo) GardenFx(t, bin, to, nTo);
        }
    }
    if ((made || up || plots) && InterlockedIncrement(&gGardenLogs) <= 60)
        Log(L"jardín: %d fabricados, %d a otro cubo, %d a parcelas (cubos %d/%d/%d/%d, parcelas %d)", made, up, plots, gGBinN[0], gGBinN[1], gGBinN[2], gGBinN[3], gGPlotN);
}
// 1.26: el reparto ya no depende del temporizador de los cubos (se para sin jugadores cerca). Cualquier evento de un actor de jugador (equipo >= 50000,
// siempre en el nivel persistente) recuerda la lista de actores de ese mundo, y con cualquier evento se hace una pasada cada 3 s (piezas: cada 1 s).
static void MainTick(char* self) {
    static ULONGLONG lastG = 0, lastP = 0, lastL = 0; const ULONGLONG now = GetTickCount64();
    if (gServerRules) return;   // jugador unido a un servidor: manda él
    if (now - lastL >= 1000 && *(int*)(self + A->teamOff) >= 50000 && *(unsigned char*)(self + A->roleOff) == 3) {
        RawArray* l = LevelActors(self); void* w = ActorWorld(self);
        if (l && w) { if (w != gMainWorld) { gPickN = 0; Log(L"PURE PvP: mundo de la partida %p (%d actores)", w, l->Num); } gMainActs = l; gMainWorld = w; lastL = now; }
    }
    if (!gMainActs || (now - lastP < 1000 && now - lastG < 3000)) return;
    if (ActorWorld(self) != gMainWorld) { if (now - lastL > 30000) { gMainActs = nullptr; gMainWorld = nullptr; gPickN = 0; } return; }
    if (now - lastP >= 1000) { lastP = now; PickPass(); }
    if (now - lastG >= 3000 && GardenInit()) { const double dt = lastG ? (double)min(now - lastG, 30000ull) : 0; lastG = now; GardenPass(self, gMainActs, dt); }
}
// true = este reparto sustituye al del cubo
static bool GardenTimer(char* self) {
    if (!gPvPActive || *(unsigned char*)(self + A->roleOff) != 3 || GardenKind(self) < 2 || GardenKind(self) > 5) return false;
    if (!GardenInit()) return false;
    return true;   // 1.26: el reparto lo hace MainTick; aquí solo se evita el original
}
static void GardenPullAll(char* gardener, char* pc) {
    if (*(unsigned char*)(gardener + A->roleOff) != 3 || !pc) return;
    if (!GardenInit()) return;
    if (*(int*)(pc + A->teamOff) != *(int*)(gardener + A->teamOff)) return;
    char* inv = *(char**)(gardener + gGInv); char* fn = LoadObj(L"/Script/DNL.ShooterPlayerController:ServerTransferAllFromRemoteInventory");
    Log(L"jardín: Pull All Items %s", inv && fn ? L"" : L"(no disponible)");
    if (inv && fn) CallFn(pc, fn, &inv);
}
static void HookProcessEvent(void* self, void* func, void* params) {
    if (gPvPActive && func && self) {
        bool done = false;
        __try { MainTick((char*)self); } __except (EXCEPTION_EXECUTE_HANDLER) { gMainActs = nullptr; gMainWorld = nullptr; if (InterlockedIncrement(&gGardenLogs) <= 60) Log(L"PURE PvP: error en la pasada periódica"); }
        __try { done = FuncKind(func) == 6 && GardenTimer((char*)self); } __except (EXCEPTION_EXECUTE_HANDLER) { if (InterlockedIncrement(&gGardenLogs) <= 40) Log(L"jardín: error en el reparto"); done = true; }
        if (done) return;
    }
    if (gProfiling) {
        InterlockedIncrement(&gProfTotal);
        ProfCount(gProfFunc, func);
        ProfCount(gProfClass, self ? (void*)Q((char*)self + 0x10) : nullptr);
    }
    if (gCFActive && func) {
        int kind = 1;
        __try { kind = FuncKind(func); } __except (EXCEPTION_EXECUTE_HANDLER) { kind = 1; }
        if (kind == 5) { if (gProfiling && params) CountPooledTemplate(*(void**)params); }
        else if ((kind == 2 || kind == 3) && ThrottleEvent(self, kind, params)) { InterlockedIncrement(&gThrottled); return; }
    }
    gProcEventOrig(self, func, params);
}
static bool ObjName(void* obj, wchar_t* out, int max) {
    out[0] = 0;
    if (!obj || !Readable((char*)obj + 0x18, 4)) return false;
    int idx = *(int*)((char*)obj + 0x18);
    char* names = (char*)Q(gBase + (A == &kGame ? kProfGame.gnames : kProfServer.gnames));
    if (!names || idx < 0 || idx >= 128 * 16384) return false;
    char* chunk = (char*)Q(names + (idx / 16384) * 8); if (!chunk) return false;
    char* e = (char*)Q(chunk + (idx % 16384) * 8); if (!e || !Readable(e, 0x10 + 2)) return false;
    bool wide = (*(int*)e & 1) != 0; int i = 0;
    if (wide) { const wchar_t* s = (const wchar_t*)(e + 0x10); for (; i < max - 1 && Readable(s + i, 2) && s[i]; ++i) out[i] = s[i]; }
    else { const char* s = e + 0x10; for (; i < max - 1 && Readable(s + i, 1) && s[i]; ++i) out[i] = (wchar_t)(unsigned char)s[i]; }
    out[i] = 0; return true;
}
static void ProfTop(ProfSlot* t, bool isFunc, const wchar_t* title) {
    struct Item { void* k; LONG n; } top[12] = {}; LONG total = 0;
    for (int i = 0; i < kProfSlots; ++i) {
        LONG n = InterlockedExchange(&t[i].n, 0); if (!n) continue; total += n;
        for (int j = 0; j < 12; ++j) if (n > top[j].n) { memmove(top + j + 1, top + j, (11 - j) * sizeof(Item)); top[j] = { t[i].key, n }; break; }
    }
    wchar_t line[2048]; int len = swprintf_s(line, L"  %s:", title);
    for (int j = 0; j < 12 && top[j].n; ++j) {
        wchar_t a[96], b[96]; ObjName(top[j].k, a, 96); b[0] = 0;
        if (isFunc && top[j].k) ObjName((void*)Q((char*)top[j].k + 0x20), b, 96);
        len += swprintf_s(line + len, 2048 - len, isFunc ? L" %s.%s=%ld" : L" %s%s=%ld", b, a, top[j].n);
        if (len > 1900) break;
    }
    Log(L"%s", line);
}
static DWORD WINAPI ProfReporter(LPVOID) {
    for (;;) {
        Sleep(2000);
        __try {
            if (!gProfiling) {   // sin diagnóstico: solo un aviso cuando se han limitado efectos (como mucho cada 60 s)
                static int ticks = 0; if (++ticks < 30) continue; ticks = 0;
                LONG th = InterlockedExchange(&gThrottled, 0);
                if (th) Log(L"efectos por golpe: %ld omitidos en el último minuto", th);
                LogPoolFx(L"en el último minuto");
                continue;
            }
            LONG tot = InterlockedExchange(&gProfTotal, 0);
            Log(L"diagnóstico: %ld eventos en 2 s (%ld efectos por golpe omitidos)", tot, InterlockedExchange(&gThrottled, 0));
            ProfTop(gProfFunc, true, L"funciones"); ProfTop(gProfClass, false, L"clases"); ProfTop(gProfTemplate, false, L"partículas del pool");
            LogPoolFx(L"en 2 s");
        } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"diagnóstico: error al escribir"); }
    }
    return 0;
}
// Community Fixes (1.7): con las torres disparando a una criatura, el diagnóstico (5-dic-2026) mostró ~280 partículas del pool por
// segundo de dos plantillas: el fogonazo de cada disparo (DAL_Special_ElementalTower_EnergyBall_attack_cast, 10 emisores) y la
// chispa de impacto en la criatura (dnl_material_bullet02). Las dos salen de UGameplayStatics::SpawnEmitterAtLocation (juego
// 0x155FD80, la que enlaza OnSystemFinished con WorldSettings.PooledParticleSystemFinished). Solo para esas dos plantillas: se omite
// un efecto si ya se creó otro igual a menos de 2,5 m hace menos de 0,15 s, y como mucho 30 por segundo de cada una. Devolver nulo
// ya ocurre en el juego (recorte por distancia) y los llamadores lo comprueban; el que no lo comprueba (0x74785B) nunca se limita.
// Solo en el cliente: el servidor dedicado no dibuja partículas.
typedef void* (*SpawnEmitterFn)(void* ctx, void* tmpl, const float* loc, void* rot, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9);
static SpawnEmitterFn gSpawnEmitterOrig = nullptr;
static const DWORD kSpawnEmitterGame = 0x155FD80, kSpawnEmitterUnsafeRet = 0x747860;
struct TmplKind { void* t; int kind; };
static TmplKind gTmplKind[512];
static volatile LONG gPoolDropped[3] = {}, gPoolPassed[3] = {};
struct RecentFx { float x, y, z; ULONGLONG at; };
static RecentFx gRecentFx[3][32]; static int gRecentNext[3] = {};
static ULONGLONG gFxWindow[3] = {}; static LONG gFxWindowCount[3] = {};
static int TemplateKind(void* t) {
    if (!t) return 0;
    TmplKind& s = gTmplKind[((uintptr_t)t >> 4) & 511];
    if (s.t == t) return s.kind;
    int kind = 0; wchar_t nm[96];
    __try {
        if (ObjName(t, nm, 96)) {
            if (wcscmp(nm, L"DAL_Special_ElementalTower_EnergyBall_attack_cast") == 0) kind = 1;
            else if (wcscmp(nm, L"dnl_material_bullet02") == 0) kind = 2;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { kind = 0; }
    s.t = t; s.kind = kind; return kind;
}
static bool ThrottleFx(int kind, const float* loc) {
    ULONGLONG now = GetTickCount64();
    if (now - gFxWindow[kind] >= 1000) { gFxWindow[kind] = now; gFxWindowCount[kind] = 0; }
    if (gFxWindowCount[kind] >= 30) return true;
    if (loc && Readable((void*)loc, 12)) {
        for (const RecentFx& r : gRecentFx[kind]) {
            if (now - r.at >= 150) continue;
            float dx = r.x - loc[0], dy = r.y - loc[1], dz = r.z - loc[2];
            if (dx * dx + dy * dy + dz * dz < 250.f * 250.f) return true;
        }
        RecentFx& n = gRecentFx[kind][gRecentNext[kind]++ & 31]; n.x = loc[0]; n.y = loc[1]; n.z = loc[2]; n.at = now;
    }
    ++gFxWindowCount[kind]; return false;
}
static void* HookSpawnEmitter(void* ctx, void* tmpl, const float* loc, void* rot, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9) {
    if (gCFActive && (unsigned char*)_ReturnAddress() != (unsigned char*)gBase + kSpawnEmitterUnsafeRet) {
        int kind = TemplateKind(tmpl);
        if (kind) {
            if (ThrottleFx(kind, loc)) { InterlockedIncrement(&gPoolDropped[kind]); return nullptr; }
            InterlockedIncrement(&gPoolPassed[kind]);
        }
    }
    return gSpawnEmitterOrig(ctx, tmpl, loc, rot, a5, a6, a7, a8, a9);
}
static void LogPoolFx(const wchar_t* period) {
    LONG d1 = InterlockedExchange(&gPoolDropped[1], 0), d2 = InterlockedExchange(&gPoolDropped[2], 0);
    LONG p1 = InterlockedExchange(&gPoolPassed[1], 0), p2 = InterlockedExchange(&gPoolPassed[2], 0);
    if (d1 || d2 || gProfiling)
        Log(L"partículas de torre %s: fogonazos %ld creados / %ld omitidos; chispas de impacto %ld creadas / %ld omitidas", period, p1, d1, p2, d2);
}

// Engancha AActor::ProcessEvent (para limitar los efectos por golpe) y, si existe DNLModLoader.profile, activa el diagnóstico.
static bool PatchProcessEvent(bool& profiling) {
    wchar_t flag[MAX_PATH]; GetModuleFileNameW(nullptr, flag, MAX_PATH);
    if (wchar_t* s = wcsrchr(flag, L'\\')) wcscpy_s(s + 1, MAX_PATH - (s + 1 - flag), L"DNLModLoader.profile");
    gProfiling = profiling = GetFileAttributesW(flag) != INVALID_FILE_ATTRIBUTES;
    const ProfAddrs* P = (A == &kGame) ? &kProfGame : &kProfServer;
    if (!PatchJump(P->procEvent, "48895c240848896c24104889742418574883ec20", (void*)&HookProcessEvent, 20, (void**)&gProcEventOrig)) { gProfiling = profiling = false; return false; }
    if (A == &kGame) {
        bool fx = PatchJump(kSpawnEmitterGame, "48895c24084889742410" "48897c2418554156" "4157488bec", (void*)&HookSpawnEmitter, 23, (void**)&gSpawnEmitterOrig);
        Log(L"partículas de torre (fogonazo y chispa de impacto) limitadas %s", fx ? L"sí" : L"NO");
    }
    CloseHandle(CreateThread(nullptr, 0, ProfReporter, nullptr, 0, nullptr));
    return true;
}

// ---------------- 1.8: muestreo de CPU (solo con el fichero DNLModLoader.sample junto al ejecutable) ----------------
// Para medir el coste del código nativo (las torres elementales son C++ puro, el diagnóstico de eventos no las ve): un hilo detiene
// el hilo principal del juego 1000 veces por segundo, anota su dirección de instrucción (por tramos de 256 bytes del ejecutable) y
// cada 20 s escribe en el registro los 40 tramos con más muestras. Sin el fichero no se hace nada.
static DWORD gMainThreadId = 0;
static DWORD WINAPI SamplerThread(LPVOID) {
    HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, gMainThreadId);
    if (!th) { Log(L"muestreo: no se pudo abrir el hilo principal"); return 0; }
    auto nt = (IMAGE_NT_HEADERS64*)(gBase + ((IMAGE_DOS_HEADER*)gBase)->e_lfanew);
    const uint64_t base = (uint64_t)gBase, size = nt->OptionalHeader.SizeOfImage, nb = size >> 8;
    uint32_t* cnt = (uint32_t*)VirtualAlloc(nullptr, nb * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!cnt) return 0;
    timeBeginPeriod(1);
    Log(L"muestreo: activo (hilo %u)", gMainThreadId);
    for (int round = 0; ; ++round) {
        memset(cnt, 0, nb * 4); uint32_t total = 0, outside = 0;
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 20000) {
            Sleep(1);
            if (SuspendThread(th) == (DWORD)-1) continue;
            CONTEXT c; c.ContextFlags = CONTEXT_CONTROL;
            BOOL ok = GetThreadContext(th, &c);
            ResumeThread(th);
            if (!ok) continue;
            ++total;
            if (c.Rip >= base && c.Rip < base + size) cnt[(c.Rip - base) >> 8]++; else ++outside;
        }
        Log(L"muestreo %d: %u muestras, %u fuera del ejecutable (%.1f%%)", round, total, outside, total ? outside * 100.0 / total : 0.0);
        for (int k = 0; k < 40; ++k) {
            uint64_t best = 0; uint32_t bv = 0;
            for (uint64_t i = 0; i < nb; ++i) if (cnt[i] > bv) { bv = cnt[i]; best = i; }
            if (!bv) break;
            Log(L"  %6.2f%%  +0x%llX", bv * 100.0 / (total ? total : 1), (unsigned long long)(best << 8));
            cnt[best] = 0;
        }
    }
}
static void StartSampler() {
    wchar_t flag[MAX_PATH]; GetModuleFileNameW(nullptr, flag, MAX_PATH);
    if (wchar_t* s = wcsrchr(flag, L'\\')) wcscpy_s(s + 1, MAX_PATH - (s + 1 - flag), L"DNLModLoader.sample");
    if (GetFileAttributesW(flag) == INVALID_FILE_ATTRIBUTES || !gMainThreadId) return;
    if (HANDLE h = CreateThread(nullptr, 0, SamplerThread, nullptr, 0, nullptr)) CloseHandle(h);
}

// 1.14: ganchos que dependen de los mods. Cada parte se instala una vez, la primera que hace falta (al arrancar o al cargar una partida
// o unirse a un servidor con ese mod); después cada gancho mira gCFActive/gPvPActive.
static void InstallModPatches() {
    static bool cf = false, pvp = false, towers = false, guide = false, events = false;
    if ((gCFActive || gPvPActive) && !events) {
        events = true; bool prof = false; bool pe = PatchProcessEvent(prof);
        Log(L"eventos (efectos por golpe y jardín) %s%s", pe ? L"sí" : L"NO", prof ? L"; diagnóstico de eventos ACTIVADO (DNLModLoader.profile)" : L"");
    }
    if (gCFActive && !cf) {
        cf = true;
        bool tDmg = false, tPerm = false, tCmd = false; PatchTeams(tDmg, tPerm, tCmd);
        Log(L"Teams: daño entre miembros %s; permisos de estructuras y criaturas %s; mapa de equipos %s",
            tDmg ? L"enganchado" : L"NO", tPerm ? L"enganchados" : L"NO", tCmd ? L"sí" : L"NO");
    }
    if ((gCFActive || gPvPActive) && !towers) { towers = true; Log(L"torres por grupos %s", PatchTowerGroups() ? L"enganchadas" : L"NO"); }
    if ((gCFActive || gPvPActive) && !guide) { guide = true; gRecord = 2; PatchQuestGuide(); gRecord = 0; }
    ToggleGroup(2, gCFActive || gPvPActive || !guide);
    if (gPvPActive && !pvp) {
        pvp = true; gRecord = 1;
        PatchStructurePickup();
        PatchShortPress();
        PatchHouseMerge();
        PatchTribeLimit();
        PatchPlatformFloors();
        PatchPvPSettings();
        PatchBola();
        Log(L"conexión: gancho de daño %s", InstallAdjustDamage() ? L"sí" : L"NO");
        gRecord = 0;
        PatchRuleSync();
        Log(L"Hub y Generador solo para su casa: %s", PatchStationUse() ? L"sí" : L"NO");
    }
    ToggleGroup(1, gPvPActive || !pvp);
    if (pvp) UseOwnRules();   // 1.16: también quita las que se cambian en caliente si PURE PvP ya no está activo
}
// Ralentización de la telaraña (Buff_Spideweb). AddStatusValueModifier (juego 0x22DF50, servidor 0x2930A0) con
// bResetExistingModifierDescriptionIndex busca el primer modificador del componente de estado con el mismo
// StatusValueModifierDescriptionIndex (juego 0x22E020, servidor 0x293164) y lo SOBRESCRIBE, sin mirar el estado ni el modo. Casi todos
// usan el índice 0, así que cualquier efecto con «reiniciar» (gancho, daño con aguante o sopor, etc.) pisaba la telaraña: en el juego
// la criatura se quedaba a -60 % para siempre (el adicional ya no volvía a 0); la 1.20/1.21 lo terminaba en el acto, y la telaraña duraba
// muy poco (2 s con la ballesta, poco en criaturas salvajes: informe de los probadores, 20-dic).
// 1.23: solo se sobrescribe un modificador del MISMO estado y con los mismos bSetValue/bSetAdditionalValue (entonces el nuevo termina
// igual que el viejo y no se pierde nada). Si no, el nuevo se añade aparte y cada uno dura lo suyo.
static bool PatchStatusModMatch() {
    const bool game = (A == &kGame);
    const DWORD site = game ? 0x22E020 : 0x293164, over = game ? 0x22E155 : 0x293237;
    const unsigned char sp = game ? 0x55 : 0x35;                                  // bSetValue/bSetAdditionalValue del nuevo en la pila
    unsigned char exp[8] = { 0x39, 0x38, 0x0F, 0x84 }; int32_t je = (int32_t)(over - (site + 8)); memcpy(exp + 4, &je, 4);
    unsigned char* s = (unsigned char*)gBase + site;
    if (memcmp(s, exp, 8) != 0) { Log(L"  bytes inesperados en %X: no se toca", site); return false; }
    unsigned char* t = AllocNear(s, 64); if (!t || llabs((long long)(t - (s + 5))) > 0x7FFF0000LL) return false;
    unsigned char c[] = {
        0x39, 0x38, 0x75, 0x17,                                                   // cmp [rax], edi (índice) / jne siguiente
        0x39, 0x70, 0xE8, 0x75, 0x12,                                             // cmp [rax-18h], esi (estado) / jne siguiente
        0x66, 0x44, 0x8B, 0x54, 0x24, sp,                                         // mov r10w, [rsp+sp] (bSetValue, bSetAdditionalValue del nuevo)
        0x66, 0x44, 0x39, 0x50, 0xFD, 0x75, 0x05,                                 // cmp [rax-3], r10w / jne siguiente
        0xE9, 0, 0, 0, 0,                                                         // jmp sobrescribir
        0xE9, 0, 0, 0, 0 };                                                       // siguiente: jmp site+8
    int32_t r1 = (int32_t)(((unsigned char*)gBase + over) - (t + 27)); memcpy(c + 23, &r1, 4);
    int32_t r2 = (int32_t)((s + 8) - (t + 32)); memcpy(c + 28, &r2, 4);
    memcpy(t, c, sizeof c);
    unsigned char j[8] = { 0xE9, 0, 0, 0, 0, 0x0F, 0x1F, 0x00 }; int32_t rel = (int32_t)(t - (s + 5)); memcpy(j + 1, &rel, 4);
    return WriteCode(s, j, 8);
}

static void ApplySessionMods(const wchar_t* why) {
    uint64_t act[64]; int na = ReadActiveMods(act, 64); bool cf = false, pvp = false;
    for (int i = 0; i < na; ++i) { if (act[i] == 3846725168ull) cf = true; if (act[i] == 3853879694ull) pvp = true; }
    if (cf == gCFActive && pvp == gPvPActive) return;
    Log(L"mods de la sesión (%s): Community Fixes %s, PURE PvP %s", why, cf ? L"sí" : L"no", pvp ? L"sí" : L"no");
    gCFActive = cf; gPvPActive = pvp; gTradeEnabled = cf || pvp; gStacksDone = false;
    InstallModPatches();
    PvPMoveCannon(L"al cambiar de mods");   // 1.15: antes de que se arme el árbol de esta partida; también devuelve la receta original
}

static DWORD WINAPI Worker(LPVOID) {
    wchar_t dir[MAX_PATH]; ExeDir(dir);
    wchar_t saved[MAX_PATH]; swprintf_s(saved, L"%s\\..\\..\\Saved", dir); CreateDirectoryW(saved, nullptr);
    wchar_t logDir[MAX_PATH]; swprintf_s(logDir, L"%s\\DNLModLoader", saved); CreateDirectoryW(logDir, nullptr);
    wchar_t logPath[MAX_PATH]; swprintf_s(logPath, L"%s\\loader.log", logDir);
    gLog = _wfsopen(logPath, L"a, ccs=UTF-8", _SH_DENYNO);   // compartido: se puede leer con el juego abierto
    Log(L"=== DNL Mod Loader %s ===", kVersion);
    auto nt = (IMAGE_NT_HEADERS64*)(gBase + ((IMAGE_DOS_HEADER*)gBase)->e_lfanew);
    Log(L"ejecutable: %s", A->exe);
    if (nt->FileHeader.TimeDateStamp != A->stamp) { Log(L"%s no es la versión analizada (marca %08X): no se cambia nada", A->exe, nt->FileHeader.TimeDateStamp); return 0; }
    // El código puede no estar aún en su forma final al cargarse este DLL: se reintenta cada 500 ms durante 2 minutos.
    bool ok = CheckVersion();
    for (int i = 0; !ok && i < 240; ++i) { Sleep(500); ok = CheckVersion(); }
    if (!ok) { Log(L"el código de %s no es el esperado: no se cambia nada", A->exe); return 0; }
    if (!PatchFolderFormats()) { Log(L"no se cambia nada"); return 0; }
    bool nameFix = InstallNameFix();
    bool tree = PatchJump(A->techInit, A->techInitHex, (void*)&HookTechInit, A->techInitStolen, (void**)&gTechInitOrig);
    bool loadMods = InstallLoadModsHook();
    bool onlyHigh = loadMods && PatchEmptyListSkip();
    bool revive = PatchReviveCapture();
    bool trade = PatchTradeSignal();
    bool staff = false; bool element = PatchElementAndStaff(staff);
    Log(L"listo: carpetas corregidas; nombre de los datos %s; árbol %s; carga de mods %s; solo ID altos %s; captura en el estanque %s; tiendas %s",
        nameFix ? L"sí" : L"NO", tree ? L"sí" : L"NO", loadMods ? L"sí" : L"NO", onlyHigh ? L"sí" : L"NO", revive ? L"bloqueada" : L"NO",
        !trade ? L"NO" : gTradeEnabled ? L"se rehacen con su lista nueva al cargar (Community Fixes)" : L"sin cambios (Community Fixes no está activo)");
    Log(L"esencias de las armaduras de llamas %s; calidad del bastón en el hechizo empuñado %s%s", element ? L"sí" : L"NO", staff ? L"sí" : L"NO",
        gCFActive ? L"" : L" (sin efecto: Community Fixes no está activo)");
    swprintf_s(gSettingsPath, L"%s\\settings.ini", logDir); LoadSettings();
    bool alliances = PatchAlliances();
    bool music = PatchCombatMusic(), guide = gCFActive || gPvPActive, console = PatchConsole();
    Log(L"alianzas %s (PreventTribeAlliances=%s); música de combate %s; guía de tareas %s; órdenes del menú %s",
        alliances ? L"enganchadas" : L"NO", gPreventAlliances ? L"True" : L"False",
        !A->combatMusic ? L"(no aplica)" : !music ? L"NO" : !gCFActive ? L"sin cambios" : gCombatMusic ? L"activada por el jugador" : L"desactivada",
        !A->guide[0] ? L"(no aplica)" : guide ? L"oculta" : L"sin cambios", !A->execCmd ? L"(no aplica)" : console ? L"sí" : L"NO");
    InstallModPatches();
    Log(L"PURE PvP %s", gPvPActive ? L"activo" : L"no activo");
    Log(L"objetos ligados al alma (cierre al morir o viajar): %s", PatchSoulBind() ? L"corregido" : L"NO");
    Log(L"ralentización de la telaraña: solo la pisa un efecto del mismo estado y tipo (dura lo suyo; sin quedarse pegada): %s", PatchStatusModMatch() ? L"sí" : L"NO");
    if (A == &kGame) Log(L"unión a servidores: lista de mods del servidor %s", PatchJoin() ? L"sí" : L"NO");
    StartSampler();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const wchar_t* name = wcsrchr(exe, L'\\'); name = name ? name + 1 : exe;
        if (_wcsicmp(name, kGame.exe) == 0) A = &kGame;
        else if (_wcsicmp(name, kServer.exe) == 0) A = &kServer;
        else return TRUE;
        wchar_t off[MAX_PATH]; wcscpy_s(off, exe); if (wchar_t* s = wcsrchr(off, L'\\')) wcscpy_s(s + 1, MAX_PATH - (s + 1 - off), L"DNLModLoader.disable");
        if (GetFileAttributesW(off) != INVALID_FILE_ATTRIBUTES) return TRUE;
        InitializeCriticalSection(&gLogLock);
        gMainThreadId = GetCurrentThreadId();
        gBase = (char*)GetModuleHandleW(nullptr);
        if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    }
    return TRUE;
}
