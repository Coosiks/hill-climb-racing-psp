#if defined(__PSP__)
#include <pspkernel.h>
#include <pspdebug.h>
#include <unistd.h>
#include "core/fpu.h"

PSP_MODULE_INFO("HillClimbRacing", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-4096); // Allocate all available user partition memory minus 4 MB headroom for savedata_utility.prx & CFW
#endif

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "core/System.h"
#include "core/Game.h"
#include "core/Config.h"
#include "graphics/Renderer2D.h"
#include "graphics/ParticleSystem.h"

int main(int argc, char* argv[]) {
#if defined(__PSP__)
    fpu_no_exceptions();
    // Change working directory to EBOOT's directory so relative asset paths work
    if (argc > 0 && argv[0]) {
        char dir[256];
        strncpy(dir, argv[0], sizeof(dir));
        dir[sizeof(dir) - 1] = '\0';

        char* slash = strrchr(dir, '/');
        if (!slash) slash = strrchr(dir, '\\');
        if (slash) {
            *slash = '\0';
            chdir(dir);
        }
    }
#endif

    // Load external data-driven configurations
    Config::LoadAll();

    // Check for game assets (Bring Your Own APK model)
#if defined(__PSP__)
    FILE* testFile = fopen("assets/Car.tex", "rb");
#else
    FILE* testFile = fopen("assets/Car.png", "rb");
    if (!testFile) testFile = fopen("assets/Car.tex", "rb");
#endif
    if (!testFile) {
#if defined(__PSP__)
        pspDebugScreenInit();
        pspDebugScreenPrintf("==================================================\n");
        pspDebugScreenPrintf("          HILL CLIMB RACING PSP (v1.0.0)\n");
        pspDebugScreenPrintf("==================================================\n\n");
        pspDebugScreenPrintf("ERROR: Game assets not found in 'assets/'!\n\n");
        pspDebugScreenPrintf("This is an unofficial fan reimplementation.\n");
        pspDebugScreenPrintf("Original game assets are NOT distributed with it.\n\n");
        pspDebugScreenPrintf("Please:\n");
        pspDebugScreenPrintf("1. Provide your legally owned HCR APK\n");
        pspDebugScreenPrintf("2. Run 'python3 tools/convert_assets.py --apk <apk_path>'\n");
        pspDebugScreenPrintf("3. Copy 'assets' folder alongside EBOOT.PBP\n\n");
        pspDebugScreenPrintf("Exiting to XMB in 10 seconds...\n");
        sceKernelDelayThread(10 * 1000 * 1000);
        sceKernelExitGame();
#else
        printf("==================================================\n");
        printf("          HILL CLIMB RACING PC (v1.0.0)\n");
        printf("==================================================\n\n");
        printf("ERROR: Game assets not found in 'assets/'!\n");
        printf("Original game assets are NOT distributed with this repository.\n\n");
        printf("Please run:\n");
        printf("  python3 tools/convert_assets.py --apk <path/to/hcr.apk>\n");
        printf("and place assets in the 'assets/' folder.\n\n");
        const char* videoDriver = getenv("SDL_VIDEODRIVER");
        if (!videoDriver || strcmp(videoDriver, "dummy") != 0) {
            SDL_ShowSimpleMessageBox(
                SDL_MESSAGEBOX_INFORMATION,
                "Hill Climb Racing - Assets Required",
                "Game assets were not found in 'assets/'.\n\n"
                "This asset-free build contains zero copyrighted assets.\n"
                "Extract them from your own HCR v1.30.0 Android APK:\n"
                "  python3 tools/convert_assets.py --apk <path/to/hcr.apk> --out assets",
                NULL);
        }
#endif
        return -1;
    }
    fclose(testFile);

    if (!System::Init()) {
        return -1;
    }

    Renderer2D::Init();

    {
        Game game;
        if (game.Init()) {
            game.Run();
        }
    }

    ParticleSystem::Shutdown();
    System::Shutdown();

#if defined(__PSP__)
    sceKernelExitGame();
#endif
    return 0;
}
