// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 仅用于注入故障。先发送旧回执，再发送长度错误的重复回执。
self.postMessage({ready: self.location.hash === '#version' ? 1 : 3, manifest: self.location.hash === "#manifest" ? "" : "@PROBE_MANIFEST@"});
self.onmessage = ({data}) => {
  if(self.location.hash==='#timeout')return;
  if(self.location.hash==='#crash')throw Error('故障注入');
  self.postMessage({ticket: 0, ok: 1, buffer: data.buffer});
  const invalid = {ticket: data.ticket, ok: 1, buffer: new ArrayBuffer(0)};
  self.postMessage(invalid);
  self.postMessage(invalid);
};
