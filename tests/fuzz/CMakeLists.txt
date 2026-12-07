ot_add_fuzz_target(args args_fuzz.c LIBS ot_platform_args)
ot_add_fuzz_target(tbl tbl_fuzz.c LIBS ot_core)
ot_add_fuzz_target(model model_fuzz.c LIBS ot_tracer)
ot_add_fuzz_target(palette palette_fuzz.c LIBS ot_tracer)
