// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 消息使用独立缓冲区。调用操作后重新读取可能因堆扩容失效的视图。
Module['onRuntimeInitialized'] = () => {
  self.onmessage = ({data: {ticket, op, buffer, limit}}) => {
    const n = buffer.byteLength;
    if (!(buffer instanceof ArrayBuffer) || !n || n > 16777216 ||
        !Number.isInteger(limit) || limit <= 0 || limit > 67108864) throw Error('length');
    const p = _malloc(n + 4);
    if (!p) throw Error('allocation');
    try {
      HEAPU8.set(new Uint8Array(buffer), p + 4);
      const offset = _dispatch(op, p + 4, n, limit, p) >>> 0;
      const size = offset ? HEAPU32[p >>> 2] : 0;
      if (offset && (!size || size > limit || offset + size > HEAPU8.length)) throw Error('range');
      const result = HEAPU8.slice(offset, offset + size).buffer;
      self.postMessage({ticket, ok: offset ? 1 : 0, buffer: result}, [result]);
    } finally {
      _release_result();
      _free(p);
    }
  };
  self.postMessage({ready: 3, manifest: '@manifest@'});
};
