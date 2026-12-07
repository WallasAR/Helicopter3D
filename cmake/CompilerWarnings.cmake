function(h3d_apply_warnings target_name)
  if(MSVC)
    target_compile_options(${target_name} PRIVATE
      /W4
      /WX
      /permissive-
      /utf-8
    )
    target_compile_definitions(${target_name} PRIVATE
      _CRT_SECURE_NO_WARNINGS
      NOMINMAX
    )
  else()
    target_compile_options(${target_name} PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      -Werror
    )
  endif()
endfunction()
