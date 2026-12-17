/* Emu71/DOS 2.45 USERPC.C function-key assignments, in F1–F12 order.
 * The first label/key is unshifted, the second uses host Shift.
 * 169/170 are the DOS sticky f/g actions, mapped to the calculator keys.
 */
#define TERMINAL_FUNCTION_KEYS(X) \
	X("f",     169, "OFF",   99) \
	X("g",     170, "CONT", 112) \
	X("RUN",    46, "SST",  102) \
	X("USER",  109, "1 USER",165) \
	X("EDIT",   85, "FETCH", 89) \
	X("CAT",    86, "LIST",  90) \
	X("NAME",   87, "DELETE", 91) \
	X("COPY",   93, "PURGE", 88) \
	X("CALL",   71, "INPUT", 75) \
	X("GOSUB",  72, "PRINT", 76) \
	X("RETURN",  73, "DISP",  77) \
	X("GOTO",   74, "AUTO",  92)
