# Writes OUT (a .cpp) holding the REGULAR and BOLD font files as byte arrays.
function(embed var path out_text)
    file(READ "${path}" hex HEX)
    string(LENGTH "${hex}" len)
    math(EXPR bytes "${len} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
    # line breaks every 32 bytes keep the file editor-friendly
    string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){32})" "\\1\n" hex "${hex}")
    set(${out_text} "extern const unsigned char ${var}[] = {\n${hex}\n};\nextern const unsigned int ${var}_size = ${bytes};\n" PARENT_SCOPE)
endfunction()

embed(gt4l_font_regular "${REGULAR}" a)
embed(gt4l_font_bold "${BOLD}" b)
embed(gt4l_banner "${BANNER}" c)
file(WRITE "${OUT}" "// Generated from the DejaVu fonts (see third_party/fonts/dejavu/LICENSE) and the GT4 cover art.\n${a}\n${b}\n${c}")
