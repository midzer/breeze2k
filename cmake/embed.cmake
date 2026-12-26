# Writes a file as a C array: cmake -DINPUT=... -DOUTPUT=... -DNAME=... -P embed.cmake
file(READ "${INPUT}" hex HEX)
string(LENGTH "${hex}" digits)
math(EXPR size "${digits} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
file(WRITE "${OUTPUT}" "#include \"data/assets.h\"\n\n"
  "static const uint8_t bytes[${size}] = {${bytes}};\n"
  "const Asset ${NAME} = {bytes, ${size}};\n")
