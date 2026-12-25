# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""用临时源码树验证依赖诊断，不修改工作树中的生产文件。"""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_includes import check


class FoundationIncludesTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def test_profiling_is_independent_and_implementation_only(self):
        header = '#include <caors/profiling/profiling.h>\n'
        self.write("include/caors/profiling/profiling.h", "#include <caors/core/value.h>\n")
        for path in ("execution/bounded_queue", "execution/thread_pool", "jobs/scheduler"):
            self.write(f"src/caors/{path}.cpp", header)
        self.write("include/caors/jobs/scheduler.h", header)
        self.write("include/caors/execution/queue.h", header)
        self.assertCountEqual(check(self.root), [
            "include/caors/profiling/profiling.h:1: profiling -> core (#include caors/core/value.h)",
            "include/caors/jobs/scheduler.h:1: jobs -> profiling (#include caors/profiling/profiling.h)",
            "include/caors/execution/queue.h:1: execution -> profiling (#include caors/profiling/profiling.h)",
        ])

    def test_background_only_uses_platform_detection_at_web_boundary(self):
        for path in ("include/caors/background/compute_module.h", "src/caors/background/web_backend.cpp"):
            self.write(path, "#include <caors/platform/detection.h>\n#include <caors/platform/system.h>\n")
        self.write("src/caors/background/service.cpp", "#include <caors/platform/detection.h>\n")
        self.assertCountEqual(check(self.root), [
            "include/caors/background/compute_module.h:2: background -> platform (#include caors/platform/system.h)",
            "src/caors/background/web_backend.cpp:2: background -> platform (#include caors/platform/system.h)",
            "src/caors/background/service.cpp:1: background -> platform (#include caors/platform/detection.h)",
        ])

    def test_public_and_private(self):
        self.write("include/caors/base/bad.h",
                   '// #include "caors/meta.h"\n#include <caors/serialization/native.h>\n')
        self.write("include/caors/containers/vector.h", "#include <vector>\n")
        self.write("src/caors/memory/pool.cpp", '#include "detail/pool.hpp"\n')
        self.write("src/caors/memory/detail/pool.hpp",
                   '#include "../../../../include/caors/containers/vector.h"\n')
        self.assertEqual(check(self.root), [
            "include/caors/base/bad.h:2: base -> serialization (#include caors/serialization/native.h)",
            "src/caors/memory/detail/pool.hpp:1: memory -> containers "
            "(#include ../../../../include/caors/containers/vector.h)",
        ])

    def test_umbrella_and_forwarders(self):
        self.write("include/caors/containers/items.h", '#include "caors/config.h"\n')
        self.write("include/caors/config.h", '#include "forward.h"\n')
        self.write("include/caors/forward.h", '#include "config.h"\n#include "platform/os.h"\n')
        self.write("include/caors/platform/os.h", "")
        self.write("src/caors/base/bad.cpp", '#include <caors/memory.h>\n')
        self.write("include/caors/memory.h", '#include "caors/memory/pool.h"\n')
        self.write("include/caors/memory/pool.h", "")
        self.assertEqual(check(self.root), [
            "src/caors/base/bad.cpp:1: base -> memory (#include caors/memory.h)",
            "include/caors/containers/items.h:1 -> include/caors/config.h:1 -> "
            "include/caors/forward.h:2: containers -> platform (#include platform/os.h)",
        ])

    def test_only_literal_directives_report_the_original_line(self):
        self.write("src/caors/base/check.cpp", "\n".join([
            "/*", '#include "caors/meta/type.h"', "*/",
            'auto sample = R"doc(', "#include <caors/math.h>", ')doc";',
            "// comment \\", '#include "caors/core/storage.h"',
            "#if SOME_PLATFORM", '#include /* check */ \\', '    <caors/events/signal.h>', "#endif",
        ]))
        self.assertEqual(check(self.root), [
            "src/caors/base/check.cpp:10: base -> events (#include caors/events/signal.h)",
        ])

    def test_reflection_and_serialization_boundaries(self):
        self.write("include/caors/meta/path.h", '#include <caors/data/path.h>\n')
        self.write("include/caors/data/path.h", '#include <caors/meta/path.h>\n')
        self.write("include/caors/math/vector.h", "")
        self.write("include/caors/serialization.h",
                   '#include <caors/math.h>\n#include <caors/integration/math_serialization.h>\n')
        self.assertEqual(check(self.root), [
            "include/caors/data/path.h:1: data -> meta (#include caors/meta/path.h)",
            "include/caors/serialization.h:1: serialization -> math (#include caors/math.h)",
            "include/caors/serialization.h:2: serialization -> integration "
            "(#include caors/integration/math_serialization.h)",
        ])

    def test_runtime_directions_and_math_isolation(self):
        self.write("include/caors/math/vector.h", "#include <glm/vec3.hpp>\n")
        self.write("src/caors/execution/bad.cpp", '#include "caors/async/task.h"\n')
        self.write("include/caors/events/bad.h", '#include "caors/integration/events_async.h"\n')
        self.write("include/caors/jobs/bad.h", "#include <glm/vec3.hpp>\n")
        failures = check(self.root)
        self.assertEqual(len(failures), 3)
        errors = "\n".join(failures)
        for edge in ("execution -> async", "events -> integration", "jobs -> glm"):
            self.assertIn(edge, errors)

    def test_adapter_boundaries(self):
        self.write("include/caors/integration/math_meta.h",
                   '#include "detail/math_types.h"\n')
        self.write("include/caors/integration/detail/math_types.h",
                   '#include "caors/integration/math_type_declaration.h"\n')
        self.write("include/caors/integration/math_type_declaration.h", '#include "caors/math/types.h"\n')
        self.write("src/caors/integration/events_async.cpp", '#include "caors/async/task.h"\n')
        self.assertEqual(check(self.root), [])
        self.write("src/caors/integration/events_async.cpp",
                   '#include "caors/integration/events_execution.h"\n#include "caors/jobs/scheduler.h"\n')
        self.write("include/caors/integration/new.h", "")
        errors = "\n".join(check(self.root))
        self.assertIn("integration/events_async -> integration/events_execution", errors)
        self.assertIn("integration/events_async -> jobs", errors)
        self.assertIn("integration/new.h: 未登记适配器依赖规则", errors)

    def test_shared_private_header(self):
        self.write("src/caors/memory/pool.cpp", '#include "../detail/shared.h"\n')
        self.write("src/caors/detail/shared.h", '#include <caors/serialization/native.h>\n')
        self.assertEqual(check(self.root), [
            "src/caors/memory/pool.cpp:1 -> src/caors/detail/shared.h:1: "
            "memory -> serialization (#include caors/serialization/native.h)",
        ])

    def test_identity_and_core_exceptions_are_local(self):
        self.write("src/caors/identity/guid/guid.cpp", '#include <caors/platform/secure_random.h>\n')
        self.write("include/caors/core/owned_object.h", '#include <caors/identity/type_id.h>\n')
        self.assertEqual(check(self.root), [])
        self.write("include/caors/forward.h", '#include <caors/identity/type_id.h>\n')
        self.write("src/caors/core/byte_buffer.cpp", '#include <caors/forward.h>\n')
        self.write("include/caors/core/owned_object.h", '#include <caors/identity/string_name.h>\n')
        self.write("src/caors/identity/runtime/string_name.cpp", '#include <caors/platform/secure_random.h>\n')
        self.assertEqual(check(self.root), [
            "src/caors/identity/runtime/string_name.cpp:1: identity -> platform "
            "(#include caors/platform/secure_random.h)",
            "include/caors/core/owned_object.h:1: core -> identity (#include caors/identity/string_name.h)",
            "src/caors/core/byte_buffer.cpp:1 -> include/caors/forward.h:1: core -> identity "
            "(#include caors/identity/type_id.h)",
        ])

    def test_allowed_edges_and_conditional_branches(self):
        self.write("include/caors/containers/items.h", '#include <caors/memory.h>\n')
        self.write("include/caors/memory.h", '#include "caors/memory/pool.h"\n')
        self.write("include/caors/memory/pool.h", '#include "caors/platform/os.h"\n')
        self.write("include/caors/platform/os.h", '#include "caors/base/result.h"\n')
        self.write("include/caors/base/result.h", '#include <vector>\n')
        self.assertEqual(check(self.root), [])
        self.write("include/caors/memory.h", '#if defined(SOME_PLATFORM)\n# include <glm/vec2.hpp>\n#endif\n')
        self.assertEqual(check(self.root), [
            "include/caors/memory.h:2: memory -> glm (#include glm/vec2.hpp)",
        ])


if __name__ == "__main__":
    unittest.main()
