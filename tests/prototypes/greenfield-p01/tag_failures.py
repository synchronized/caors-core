# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""按当前 STL 实际分配次数，逐点在新进程中模拟标签注册 OOM。"""

import re
import subprocess
import sys

probe = [sys.argv[1], "tag"]
control = subprocess.check_output([*probe, "0"], text=True, timeout=10)
count = int(re.fullmatch(r"raw_calls=(\d+)\s*", control).group(1))
for index in range(1, count + 1):
    subprocess.run([*probe, str(index)], check=True, timeout=10)
print(f"verified {count} tag allocation failure points")
