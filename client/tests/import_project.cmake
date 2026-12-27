# Imports the Godot project, retrying once. In Godot 4.5 and 4.6, the first headless import of a fresh
# checkout can crash on exit when an extension is present, after its work is done:
# https://github.com/godotengine/godot/issues/111645
# Usage: cmake -DGODOT=<program> -DPROJECT=<client folder> -P import_project.cmake
foreach(attempt first second)
  execute_process(COMMAND ${GODOT} --headless --path ${PROJECT} --import
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
  if(result EQUAL 0)
    message("${output}")
    return()
  endif()
endforeach()
message(FATAL_ERROR "FAIL: Godot could not import the project (${result})\n${output}")
