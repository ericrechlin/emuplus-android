/* Emu48+ version, shared by the application and its resources:
   MAJOR.MINOR.BUILD.FACE, followed by -previewN while PREVIEW is not 0.
   Emu48+ is based on Emu48 1.68. Its release numbers continue from there.
   FACE is 0 on Windows. PREVIEW is 0 for a public release. */
/* A new number here is also written into PLUS_RC_VERSION below, by hand: a build does not do it. */
#define PLUS_MAJOR 1
#define PLUS_MINOR 69
#define PLUS_BUILD 0
#define PLUS_FACE 0
#define PLUS_PREVIEW 0
#define PLUS_STR_INNER(x) #x
#define PLUS_STR(x) PLUS_STR_INNER(x)
#define PLUS_UPSTREAM PLUS_STR(PLUS_MAJOR) "." PLUS_STR(PLUS_MINOR)
#if PLUS_PREVIEW
#define PLUS_SUFFIX "-preview" PLUS_STR(PLUS_PREVIEW)
#else
#define PLUS_SUFFIX ""
#endif
#define PLUS_NUMBER PLUS_UPSTREAM "." PLUS_STR(PLUS_BUILD) "." PLUS_STR(PLUS_FACE) PLUS_SUFFIX
#define PLUS_PRODUCT "Emu48+"
#define PLUS_UNTITLED "Untitled - " PLUS_PRODUCT
#define PLUS_TITLE PLUS_PRODUCT " " PLUS_NUMBER

/* The same as TCHAR strings for the program. Visual C++ 6 widens only the first of the literals that a macro
   expands to, and then refuses to join it to the others (C2308), so each literal is widened here. */
#if !defined RC_INVOKED
#if PLUS_PREVIEW
#define PLUS_SUFFIX_T _T("-preview") _T(PLUS_STR(PLUS_PREVIEW))
#else
#define PLUS_SUFFIX_T _T("")
#endif
#define PLUS_NUMBER_T _T(PLUS_STR(PLUS_MAJOR)) _T(".") _T(PLUS_STR(PLUS_MINOR)) _T(".") \
                      _T(PLUS_STR(PLUS_BUILD)) _T(".") _T(PLUS_STR(PLUS_FACE)) PLUS_SUFFIX_T
#define PLUS_PRODUCT_T _T(PLUS_PRODUCT)
#define PLUS_TITLE_T PLUS_PRODUCT_T _T(" ") PLUS_NUMBER_T
#define PLUS_UNTITLED_T _T("Untitled - ") PLUS_PRODUCT_T
#endif

/* The version resource shows the version above: FILEVERSION and PRODUCTVERSION take its four numbers. Its
   two strings are written out here, as Visual C++ 6's rc.exe is not relied on to stringize or join literals;
   tools/check_exe_version.py compares them with the numbers in every Windows package. */
#define PLUS_RC_VERSION "1.69.0.0"
