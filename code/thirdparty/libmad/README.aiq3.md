# libmad source provenance

libmad 0.16.4 is sourced from `openmohaa/code/thirdparty/libmad` at OpenMoHAA commit `a2f340195975f4f042e28a60b62561dd9a0b2700`. The 33 vendored original library, license and build files are unchanged. The upstream `.github/workflows/build.yml` CI workflow is intentionally omitted; the initial staging copy contained all 34 original files. The upstream copyright and GPL-2.0-or-later license are preserved in `COPYRIGHT`, `COPYING`, and the source headers.

aiq3 builds the synchronous decoder with portable C99 64-bit fixed-point arithmetic via `cmake/libraries/mad.cmake`. The upstream CMake project is retained for provenance but is not invoked. No runtime DLL or subprocess decoder is required.
