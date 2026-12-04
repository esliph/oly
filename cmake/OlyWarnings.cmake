# Warnings only on our targets (third parties do not get the flags).
function(oly_warnings target)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)

  if(OLY_WERROR)
    target_compile_options(${target} PRIVATE -Werror)
  endif()

  # Same floating-point bits on every compiler and environment: no fused multiply-add the source did not write.
  target_compile_options(${target} PRIVATE -ffp-contract=off)
endfunction()
