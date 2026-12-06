// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

extern "C" bool plugin_check(const char* test);

int main(int argc, char** argv) { return argc == 2 && plugin_check(argv[1]) ? 0 : 1; }
