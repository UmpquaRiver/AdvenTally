# adventally_set_warnings(<target>)
# Strict warnings on every compiler; optionally fatal (ADVENTALLY_WARNINGS_AS_ERRORS).
function(adventally_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
        # C4702 (unreachable code) is a code-generation warning: /external:W0 cannot
        # silence it when it comes from inlined Qt headers (qstringalgorithms.h).
        target_compile_options(${target} PRIVATE /wd4702)
        if(ADVENTALLY_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
            -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)
        if(ADVENTALLY_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
