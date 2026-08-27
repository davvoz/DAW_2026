# Warnings are opt-in per target (linked only to our own code, never to
# FetchContent'd third-party targets) so we stay warnings-as-errors on our
# code without being at the mercy of upstream warning hygiene.
add_library(daw_warnings INTERFACE)

if (MSVC)
  # C4324 (struct padded due to alignas) fires exactly where we *intend* the
  # padding, e.g. alignas(64) to keep two atomics on separate cache lines to
  # avoid false sharing — silencing it there is the point, not a compromise.
  target_compile_options(daw_warnings INTERFACE /W4 /permissive- /WX /wd4324)
else()
  target_compile_options(daw_warnings INTERFACE -Wall -Wextra -Wpedantic -Werror)
endif()
