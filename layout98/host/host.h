#ifndef host_h
#define host_h
extern int host_trace;
extern int32 host_width, host_height, host_doc_width, host_doc_height;
extern void host_note(const char *name);
extern ContextFuncs *host_functions(void);
extern int host_font_pixels(LO_TextAttr *attr);
extern void host_print_frames(void);
extern void host_run_timers(int limit);
#endif
