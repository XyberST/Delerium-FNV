// The one place the version is set: the log line and the file properties of the DLL both come from here.
#define DFNV_MAJOR 0
#define DFNV_MINOR 59
#define DFNV_STR2(x) #x
#define DFNV_STR(x) DFNV_STR2(x)
#define DFNV_VERSION DFNV_STR(DFNV_MAJOR) "." DFNV_STR(DFNV_MINOR)
