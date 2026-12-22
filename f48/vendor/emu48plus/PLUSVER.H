/* Emu48+ version, shared by the application and its resources:
   MAJOR.MINOR.BUILD.FACE, followed by -previewN while PREVIEW is not 0.
   MAJOR.MINOR is the Emu48 service pack it builds on. BUILD counts the public
   Emu48+ releases on that base after the first (the public Emu48+ 1.68 counts
   as 1.68.0.0), and starts again at 0 with a new service pack. FACE is 0 on
   Windows. PREVIEW numbers the previews and keeps counting from one public
   release to the next; it is 0 for a public release. For example,
   1.68.1.0-preview5 precedes the public release 1.68.1.0. */
#define PLUS_MAJOR 1
#define PLUS_MINOR 68
#define PLUS_BUILD 1
#define PLUS_FACE 0
#define PLUS_PREVIEW 14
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

/* The numeric file and product version of the version resource, and its
   FileVersion string. Emu48 encodes its own service pack there (1.68 is
   1,6,8,0, as in the public Emu48+ 1.68), which leaves no field for the Emu48+
   release, so these keep the values they had before this version scheme until
   that is settled. PLUS_NUMBER is the resource's ProductVersion string. */
#define PLUS_VERSION 1,68,5,0
#define PLUS_FILE_NUMBER "1.68.5.0"
