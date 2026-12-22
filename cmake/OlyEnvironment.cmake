# oly_environment(<outputVariable>): the environment this build runs in, web under Emscripten and native otherwise. A game
# calls it from its own directory scope, which has none of the engine's variables.
function(oly_environment outputVariable)
  if(EMSCRIPTEN)
    set(${outputVariable} web PARENT_SCOPE)
  else()
    set(${outputVariable} native PARENT_SCOPE)
  endif()
endfunction()
