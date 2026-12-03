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
#include <cstdio>
#include <cstdint>
#include <cwchar>
#include "version_exports.h"

static const wchar_t* kVersion = L"1.6";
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
};
static const Addrs kGame = { L"DNL.exe", 0x5DC9271D, L"WindowsNoEditor",
    0x4E5010, 0x2EC4E70, 0x1801982, "7e20488d55c0e8", 0xE3F720, 0x2C28C0, "488bc45553488d68a14881ecd8000000", 16,
    0xE9EC70, 0x329A698, 0x327DA90, 0x3331DD0, 0x4E55AA, { 0x28C53E8, 0x28C5418, 0x28C5438, 0x28C5320 },
    0x4B197F, 0x4B18EE, 0x4B18F9, 0x4B199B, 0x323D5B8, 0x16F0, 0x16FC,
    0x2F5B21, 0x2E44C0, 0x2FC890, 0x510,
    0x2E852F8, 0x2E85A68, 0x338310, 0x338350, 0x311D70, 0x312580, 0x153210, 0x31DD60, 0x3313D0, 0x3149E0, 0x1479C0,
    0x140, 0x1068, 0x558,
    0x52C9A0, 0xBDDC5D, 0x2C4C90, 0x2CD2D0, 0x16334A0, { 0x1AF971, 0x1B04B4, 0x565A67 }, 0x58CD20 };
static const Addrs kServer = { L"DNLServer.exe", 0x5DC92A95, L"WindowsServer",
    0x54EAE0, 0x2A69E48, 0x167CAD1, "7e718b35", 0xE8B0C0, 0x3293E0, "4c8bdc5553498dab18fbffff4881ecd8050000", 19,
    0xEE8910, 0x2E03478, 0x2DE6898, 0, 0x54F07A, { 0x2606EA8, 0x2606EE8, 0x2606F10, 0x26071D0 },
    0x51D26F, 0x51D1DE, 0x51D1E9, 0x51D28B, 0x2DA65B8, 0x17B0, 0x17BC,
    0xC7583E, 0x34A420, 0x3618D0, 0x5D8,
    0x2A2AB18, 0x2A2A3A8, 0x39C780, 0x39C7C0, 0x3767A0, 0x377070, 0x1B7BB0, 0x382220, 0x395950, 0x379570, 0x1AC230,
    0x200, 0x1128, 0x618,
    0x5934A0, 0xC3A02D, 0, 0, 0, { 0, 0, 0 }, 0 };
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
static int ReadActiveMods(uint64_t* out, int maxIds) {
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
static ModPlus gPlus[32]; static int gNumPlus = 0; static bool gPlusLoaded = false, gPlusMoved = false;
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
    if (gPlusLoaded) return;
    gPlusLoaded = true;
    uint64_t active[64]; int na = ReadActiveMods(active, 64);
    wchar_t exe[MAX_PATH]; ExeDir(exe);
    void* objCls = UObjectClass();
    StaticLoadObjectFn load = (StaticLoadObjectFn)(gBase + A->staticLoadObject);
    for (int i = 0; i < na && gNumPlus < 32; ++i) {
        long long folder = (long long)(int32_t)(uint32_t)active[i];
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
typedef uint64_t (*TechInitFn)(void* gd, uint64_t a2, uint64_t a3, uint64_t a4);
static TechInitFn gTechInitOrig = nullptr;
static uint64_t HookTechInit(void* gd, uint64_t a2, uint64_t a3, uint64_t a4) {
    bool willBuild = false;
    __try {
        willBuild = Readable(gd, 0x3C70) && *((char*)gd + 0x3C68) == 0;
        if (willBuild) InjectModBranches();    // solo hace algo cuando los GameDataPlus ya se cargaron (dentro de LoadGameMods)
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al añadir las ramas de los mods)"); }
    uint64_t r = gTechInitOrig(gd, a2, a3, a4);
    if (willBuild && gPlusMoved) {
        __try { LinkRewardEngrams(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(L"  (error al enlazar los engramas de las recompensas)"); }
    }
    return r;
}

// ---------------- Gancho de LoadGameMods ----------------
typedef uint64_t (*LoadModsFn)(void* self, uint64_t mods, uint64_t flag, uint64_t a4);
static LoadModsFn gOriginal = nullptr;
static uint64_t HookLoadMods(void* self, uint64_t a2, uint64_t a3, uint64_t a4) {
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
static void* gTradeDone[1024]; static int gTradeDoneN = 0; static bool gTradeEnabled = false;
static bool ArraySane(const char* a) { if (!Readable(a, 16)) return false; int n = *(const int*)(a + 8), m = *(const int*)(a + 12); return n >= 0 && n <= 4096 && m >= n; }
static void TradeSignal(void* comp) {
    if (!gTradeEnabled || !comp) return;
    const char* c = (const char*)comp + A->tradeLists;
    if (!ArraySane(c) || !ArraySane(c + 0x10) || !ArraySane(c + 0x20)) { Log(L"aviso de tienda sobre algo que no parece una tienda: no se toca"); return; }
    for (int i = 0; i < gTradeDoneN; ++i) if (gTradeDone[i] == comp) return;
    if (gTradeDoneN < 1024) gTradeDone[gTradeDoneN++] = comp;
    __try { reinterpret_cast<TradeRefreshFn>(gBase + A->tradeRefresh)(comp); Log(L"tienda rehecha con su lista nueva (%d en esta sesión)", gTradeDoneN); }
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
        0x75, 0x1D,                         // jnz original
        0x41, 0x80, 0xF8, 0x01,             // cmp r8b, 1
        0x75, 0x17,                         // jne original
        0x41, 0x80, 0xF9, 0x01,             // cmp r9b, 1
        0x75, 0x11,                         // jne original
        0x48, 0x83, 0xEC, 0x28,             // sub rsp, 28h
        0xFF, 0x15, 0x15, 0, 0, 0,          // call [rip+15h] -> TradeSignal(rcx)
        0x48, 0x83, 0xC4, 0x28,             // add rsp, 28h
        0x31, 0xC0,                         // xor eax, eax             (ningún objeto)
        0xC3,                               // ret
        0xFF, 0x25, 0, 0, 0, 0 };           // original: jmp [rip+0] -> FindItemOfTemplate
    memcpy(t, code, sizeof code); int n = sizeof code;
    *(uint64_t*)(t + n) = (uint64_t)(gBase + A->tradeFind); n += 8;    // destino del jmp
    if (n != 48) { Log(L"tiendas: puente mal formado"); return false; }
    *(uint64_t*)(t + n) = (uint64_t)&TradeSignal; n += 8;               // puntero del call: rip tras el call (t+27) + 0x15 = t+48
    DWORD old; if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(int32_t*)(call + 1) = (int32_t)(t - (call + 5));
    VirtualProtect(call, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), call, 5);
    uint64_t act[64]; int na = ReadActiveMods(act, 64);
    for (int i = 0; i < na; ++i) if (act[i] == 3846725168ull) gTradeEnabled = true;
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
static bool gCFActive = false;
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
    for (int i = 0; i < na; ++i) if (act[i] == 3846725168ull) gCFActive = true;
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

static bool WriteCode(void* p, const void* bytes, size_t n) {
    DWORD old; if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(p, bytes, n); VirtualProtect(p, n, old, &old); FlushInstructionCache(GetCurrentProcess(), p, n); return true;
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
static bool HookAreTribesAllied(void* gm, int a, int b) {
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
    if (!A->guide[0] || !gCFActive) return false;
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
static void HookExecCmd(void* ctx, FStr* cmd, void* pc) {
    const wchar_t* s = nullptr;
    __try { if (cmd && cmd->Data && cmd->Num > 3) s = cmd->Data; } __except (EXCEPTION_EXECUTE_HANDLER) { s = nullptr; }
    if (s && _wcsnicmp(s, L"CF.", 3) == 0) {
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
        return;
    }
    gExecOrig(ctx, cmd, pc);
}
static bool PatchConsole() {
    if (!A->execCmd) return false;
    return PatchJump(A->execCmd, "40534883ec30498bc0488bda4d85c0", (void*)&HookExecCmd, 15, (void**)&gExecOrig);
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
    bool music = PatchCombatMusic(), guide = PatchQuestGuide(), console = PatchConsole();
    Log(L"alianzas %s (PreventTribeAlliances=%s); música de combate %s; guía de tareas %s; órdenes del menú %s",
        alliances ? L"enganchadas" : L"NO", gPreventAlliances ? L"True" : L"False",
        !A->combatMusic ? L"(no aplica)" : !music ? L"NO" : !gCFActive ? L"sin cambios" : gCombatMusic ? L"activada por el jugador" : L"desactivada",
        !A->guide[0] ? L"(no aplica)" : guide ? L"oculta" : L"sin cambios", !A->execCmd ? L"(no aplica)" : console ? L"sí" : L"NO");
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
        gBase = (char*)GetModuleHandleW(nullptr);
        if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    }
    return TRUE;
}
