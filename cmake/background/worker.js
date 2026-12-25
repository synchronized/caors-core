// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

Module['onRuntimeInitialized'] = () => {
  self.onmessage = ({data: {ticket, op, buffer, limit}}) => {
    if (!(buffer instanceof ArrayBuffer) || !buffer.byteLength || buffer.byteLength > 2147483647 ||
        !Number.isInteger(limit) || limit <= 0 || limit > 2147483647)
      throw Error('无效计算请求');
    const size = buffer.byteLength;
    const input = _malloc(size + 4) >>> 0;
    if (!input) throw Error('计算分配失败');
    try {
      HEAPU8.set(new Uint8Array(buffer), input + 4);
      const status = _caors_compute(op, input + 4, size, limit, input);
      if (status === 3) throw Error('结果分配失败');
      const code = status === 1 ? HEAPU32[input >>> 2] : 0;
      const result = status ? new ArrayBuffer(0) : Module['caorsResult'];
      self.postMessage({ticket, status, code, buffer: result}, [result]);
    } finally {
      Module['caorsResult'] = null;
      _free(input);
    }
  };
  self.postMessage({ready: 1, manifest: UTF8ToString(_caors_manifest())});
};
