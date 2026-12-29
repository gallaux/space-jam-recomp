/* A short code in place of the host's address: "ABCD-EFG" for the usual port, "ABCDE-FGHJK" for another. The address
 * is all it holds, so no server is needed to find the game, and whoever has the code has the address. */
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
int code_of_address(const char *address, char *code, size_t size); /* "1.2.3.4:PORT"; 0 = it is not like that */
int address_of_code(const char *code, char *address, size_t size); /* 0 = no code, or mistyped */
#ifdef __cplusplus
}
#endif
