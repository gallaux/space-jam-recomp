/* SpaceJamRecomp.app: runs Contents/Resources/setup.py with the Python in the app. */
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    static char here[4096], path[4096], python[4200], setup[4200];
    char **given = calloc((size_t)argc + 6, sizeof *given);
    unsigned size = sizeof path;
    int i, n = 0;
    if (!given || _NSGetExecutablePath(path, &size) || !realpath(path, here)) return 2;
    for (i = 0; i < 2; i++) *strrchr(here, '/') = 0; /* of Contents/MacOS/SpaceJamRecomp */
    snprintf(python, sizeof python, "%s/Resources/toolchain/python/bin/python3", here);
    snprintf(setup, sizeof setup, "%s/Resources/setup.py", here);
    given[n++] = python;
    given[n++] = "-X";
    given[n++] = "utf8";
    given[n++] = "-B"; /* writes nothing into the app: it is signed */
    given[n++] = setup;
    for (i = 1; i < argc; i++)
        if (strncmp(argv[i], "-psn_", 5)) given[n++] = argv[i];
    execv(python, given);
    perror(python);
    return 2;
}
