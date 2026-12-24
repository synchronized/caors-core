// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "service.h"
#include <emscripten.h>
namespace probe {
// 用每个实例独有的记录隔离迟到消息。停止后回调不能按旧地址查找新实例。
// clang-format off
EM_JS(void, open_worker, (void* id,const char* url), {
  const registry = Module['probes'] ||= new Map();
  const rec = {state:0};
  registry.set(id,rec);
  rec.fail = () => {
    clearTimeout(rec.timer);
    rec.state=-1;
    rec.buffer=null;
    if(rec.worker)rec.worker.terminate();
  };
  try {
    const w = rec.worker = new Worker(UTF8ToString(url));
    rec.timer=setTimeout(rec.fail,10000);
    w.onerror=w.onmessageerror=rec.fail;
    w.onmessage=({data})=>{
      if(rec.state<0)return;
      if(rec.state===0){
        if(data?.ready!==1)return rec.fail();
        clearTimeout(rec.timer);
        rec.state=1;
        return;
      }
      if(rec.state!==2 || data?.ticket!==rec.ticket)return;
      if(!(data.buffer instanceof ArrayBuffer) || data.buffer.byteLength!==rec.size ||
         (data.ok!==0 && data.ok!==1))return rec.fail();
      clearTimeout(rec.timer);
      rec.buffer=data.buffer;
      rec.state=data.ok?3:4;
    };
  }catch(e){rec.fail();}
});
EM_JS(int, worker_state, (void* id), {return Module['probes'].get(id).state;});
EM_JS(int, send_worker, (void* id,unsigned ticket,const unsigned char* p,unsigned size), {
  const r=Module['probes'].get(id);
  if(r.state!==1)return 0;
  try{
    const buffer=HEAPU8.slice(p,p+size).buffer;
    r.state=2;
    r.ticket=ticket;
    r.size=size;
    r.timer=setTimeout(r.fail,10000);
    r.worker.postMessage({ticket,buffer},[buffer]);
    return 1;
  }catch(e){r.fail();return 0;}
});
EM_JS(int, receive_worker, (void* id,unsigned ticket,unsigned char* p,unsigned size), {
  const r=Module['probes'].get(id);
  if(r.state===2)return 0;
  if(r.state<0 || r.ticket!==ticket || r.size!==size)return -1;
  const ok=r.state===3;
  if(ok)HEAPU8.set(new Uint8Array(r.buffer),p);
  r.buffer=null;
  r.state=1;
  return ok?1:-1;
});
EM_JS(void, stop_worker, (void* id), {
  const registry=Module['probes'];
  registry.get(id).fail();
  registry.delete(id);
});
// clang-format on
struct web {
  explicit web(const char* url = PROBE_URL) { open_worker(this, url); }
  web(const web&) = delete;
  ~web() { stop_worker(this); }
  bool unavailable() { return worker_state(this) < 0; }
  bool ready() { return worker_state(this) > 0; }
  bool start(unsigned ticket, bytes& data) {
    return send_worker(this, ticket, data.data(), data.size());
  }
  state poll(unsigned ticket, bytes& data) {
    const int code = receive_worker(this, ticket, data.data(), data.size());
    return code < 0 ? state::failed : code ? state::done : state::pending;
  }
};
}
