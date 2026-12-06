# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""从已安装的原型包编译独立消费者。Windows 上在 x64 MSVC 开发环境运行。"""

import argparse
import os
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("prefix", type=Path)
parser.add_argument("glm", type=Path)
parser.add_argument("build", type=Path)
args = parser.parse_args()
consumer = Path(__file__).resolve().parent / "consumer"
env = os.environ.copy()
env["PATH"] = str(args.prefix.resolve() / "bin") + os.pathsep + env["PATH"]
for component in ("base", "platform", "memory", "identity", "data", "topology", "math", "all"):
    build = args.build / component
    prefixes = str(args.prefix.resolve())
    options = []
    if component in ("math", "all"):
        prefixes += ";" + str(args.glm.resolve())
    else:
        options.append("-DCMAKE_DISABLE_FIND_PACKAGE_glm=TRUE")
    subprocess.run(
        ["cmake", "-S", consumer, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
         "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", f"-DP00_COMPONENT={component}",
         f"-DCMAKE_PREFIX_PATH={prefixes}", *options], check=True, env=env)
    subprocess.run(["cmake", "--build", build, "--parallel", "2"], check=True, env=env)
    subprocess.run(["ctest", "--test-dir", build, "-V"], check=True, env=env)
