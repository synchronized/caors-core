// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "service.h"
#include <emscripten.h>
namespace probe {
// 每个实例独立持有回调。终止后旧回调只看见已失效的记录。
// clang-format off
EM_JS(void, open_worker, (void* id,const char* url,const char* signature,unsigned timeout), {
  const expected = UTF8ToString(signature);
  const registry = Module['probes'] ||= new Map();
  const rec = {state:0,timeout};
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
        if(data?.ready!==3 || data.manifest!==expected)return rec.fail();
        clearTimeout(rec.timer);
        rec.state=1;
        return;
      }
      if(rec.state!==2 || data?.ticket!==rec.ticket)return;
      if(!(data.buffer instanceof ArrayBuffer) || data.buffer.byteLength>rec.limit ||
         data.ok!==(data.buffer.byteLength?1:0))return rec.fail();
      clearTimeout(rec.timer);
      rec.buffer=data.buffer;
      rec.state=3;
    };
  }catch(e){rec.fail();}
});
EM_JS(int, worker_state, (void* id), {return Module['probes'].get(id).state;});
EM_JS(int, send_worker, (void* id,unsigned ticket,unsigned op,const unsigned char* p,unsigned size,unsigned limit), {
  const r=Module['probes'].get(id);
  if(r.state!==1)return 0;
  try{
    const buffer=HEAPU8.slice(p,p+size).buffer;
    r.state=2;
    r.ticket=ticket;
    r.limit=limit;
    r.timer=setTimeout(r.fail,r.timeout);
    r.worker.postMessage({ticket,op,buffer,limit},[buffer]);
    return 1;
  }catch(e){r.fail();return 0;}
});
EM_JS(int, result_size, (void* id,unsigned ticket), {
  const r=Module['probes'].get(id);
  if(r.state===2)return -2;
  if(r.state!==3 || r.ticket!==ticket)return -1;
  return r.buffer.byteLength;
});
EM_JS(void, receive_worker, (void* id,unsigned char* p), {
  const r=Module['probes'].get(id);
  if(p)HEAPU8.set(new Uint8Array(r.buffer),p);
  r.buffer=null;
  r.state=1;
});
EM_JS(void, stop_worker, (void* id), {
  const registry=Module['probes'];
  registry.get(id).fail();
  registry.delete(id);
});
// clang-format on
struct web {
  explicit web(const char* url = PROBE_URL, unsigned timeout = 10000) {
    open_worker(this, url, manifest, timeout);
  }
  web(const web&) = delete;
  ~web() { stop_worker(this); }
  bool unavailable() { return worker_state(this) < 0; }
  bool ready() { return worker_state(this) > 0; }
  bool start(unsigned ticket, unsigned op, bytes& data, unsigned limit) {
    return send_worker(this, ticket, op, data.data(), static_cast<unsigned>(data.size()), limit);
  }
  state poll(unsigned ticket, output& out, bool discard) {
    const int n = result_size(this, ticket);
    if (n == -2)
      return state::pending;
    if (n < 0)
      return state::failed;
    if (n && !discard)
      out = allocate(static_cast<unsigned>(n));
    receive_worker(this, out.storage.get());
    return out.storage ? state::done : state::failed;
  }
};
}
