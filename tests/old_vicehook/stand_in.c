// A stand-in for an older ViceHook.dll. old_vicehook_test.cpp writes the .def that gives it exactly that version's
// exports: every call is vhNothing, but for the few below. It never runs a script and touches nothing outside itself.
#include <windows.h>

static int g_scripts, g_keyboards, g_unregistered;

unsigned long long vhNothing(void) { return 0; }
unsigned vhVersion(void) { return STAND_IN_VERSION; }  // 0xMMmmpp
void vhScriptRegister(HMODULE module, void (*script)(void)) { if (module && script) ++g_scripts; }
void vhKeyboardRegister(void* handler) { if (handler) ++g_keyboards; }
void vhUnregister(void* what) { if (what) ++g_unregistered; }

// For the test only: exported by number, without a name, so the names are still exactly the old ViceHook's.
int vhCount(int which) { return which == 0 ? g_scripts : which == 1 ? g_keyboards : g_unregistered; }
