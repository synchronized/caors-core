// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

extern "C" int sample_value(int index);

int main() {
  return sample_value(1) == 42 ? 0 : 1;
}
