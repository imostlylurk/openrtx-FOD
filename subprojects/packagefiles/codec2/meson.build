project('codec2-vhf', 'c', default_options : ['c_std=gnu11'])

# OpenRTX shim for codec2-vhf (CMake-only upstream). Compiles the static,
# no-heap vocoder and exposes the classic codec2.h surface through the
# compat/ header so OpenRTX call sites stay untouched.

c2vhf_inc = include_directories('inc')

c2vhf_src = ['src/analysis.c',
             'src/codec2_vhf.c',
             'src/delta_lsp_cb.c',
             'src/direct_synth.c',
             'src/fft_fixed.c',
             'src/fp_math.c',
             'src/interp.c',
             'src/lpc.c',
             'src/lsp_scalar_cb.c',
             'src/nlp.c',
             'src/quantise.c',
             'src/synthesis.c',
             'src/util.c']

codec2 = static_library('codec2', c2vhf_src,
                        include_directories : c2vhf_inc,
                        c_args : ['-ffp-contract=off', '-w'],
                        install : false)

codec2_dep = declare_dependency(include_directories : c2vhf_inc,
                                link_with : codec2)
