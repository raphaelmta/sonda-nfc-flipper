# C17 para a biblioteca, C++17 para os testes (ver platformio.ini).
Import("env")

env.Append(CFLAGS=["-std=c17"], CXXFLAGS=["-std=c++17"])
