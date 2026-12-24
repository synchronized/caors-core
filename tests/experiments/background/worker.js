// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 独立入口只处理定长字节操作，视图在可能扩容的调用后重新获取。
Module['onRuntimeInitialized'] = () => {
  self.onmessage = ({data: {ticket, buffer}}) => {
    const n = buffer.byteLength;
    if (!n || n > 1048576) throw Error('length');
    const p = _malloc(n);
    if (!p) throw Error('allocation');
    HEAPU8.set(new Uint8Array(buffer), p);
    const ok = _dispatch(p,n);
    if (ok) new Uint8Array(buffer).set(HEAPU8.subarray(p,p+n));
    _free(p);
    self.postMessage({ticket,ok,buffer},[buffer]);
  };
  self.postMessage({ready:1});
};
