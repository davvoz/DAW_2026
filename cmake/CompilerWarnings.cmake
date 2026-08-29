add_library(daw_warnings INTERFACE)

if (MSVC)

  target_compile_options(daw_warnings INTERFACE /W4 /permissive- /WX /wd4324)
else()
  target_compile_options(daw_warnings INTERFACE -Wall -Wextra -Wpedantic -Werror)
endif()
