file(SHA256 "${INPUT}" hash)
file(SIZE "${INPUT}" size)
file(WRITE "${OUTPUT}" "#pragma once\ninline constexpr char finalizerSha256[] = \"${hash}\";\ninline constexpr unsigned finalizerSize = ${size};\n")
