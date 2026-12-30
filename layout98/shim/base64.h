#ifndef shim_base64_h
#define shim_base64_h
/* From the security library: atob() and btoa(). */
extern unsigned char *ATOB_AsciiToData(const char *text, unsigned int *len);
extern char *BTOA_DataToAscii(const unsigned char *data, unsigned int len);
#endif
