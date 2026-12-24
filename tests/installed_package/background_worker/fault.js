// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 空片段不握手，其他实例在接纳后模拟丢失、无响应或越界回执。
if (self.location.hash) self.postMessage({ready: 1, manifest: 'fault'});
self.onmessage = ({data}) => {
  if (self.location.hash === '#crash') throw Error('故障注入');
  if (self.location.hash === '#invalid')
    self.postMessage({ticket: data.ticket, status: 0, code: 0, buffer: new ArrayBuffer(data.limit + 1)});
};
