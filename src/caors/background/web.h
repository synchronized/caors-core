// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include <emscripten.h>

// 仅在服务实现中使用。旧回调只捕获自己的记录，无法写入重建后的服务。
// clang-format off
EM_JS(void, caors_bg_open, (void* id, const char* url, const char* signature, unsigned timeout), {
  const registry=Module['caorsBackground'] ||= new Map();
  const expected=UTF8ToString(signature);
  const r={state:0,timeout};
  registry.set(id,r);
  r.fail=()=>{
    clearTimeout(r.timer);
    r.state=-1;
    r.data=null;
    if(r.worker)r.worker.terminate();
  };
  try {
    const w=r.worker=new Worker(UTF8ToString(url));
    r.timer=setTimeout(r.fail,timeout);
    w.onerror=w.onmessageerror=r.fail;
    w.onmessage=({data})=>{
      if(r.state<0)return;
      if(r.state===0){
        if(data?.ready!==1||data.manifest!==expected)return r.fail();
        clearTimeout(r.timer);
        r.state=1;
        return;
      }
      if(r.state!==2)return;
      if(!data || !Number.isInteger(data.ticket))return r.fail();
      if(data.ticket!==r.ticket)return;
      if(!(data.buffer instanceof ArrayBuffer)||data.buffer.byteLength>r.limit||
         ![0,1,2].includes(data.status)||!Number.isInteger(data.code)||
         data.code<0||data.code>4294967295||(data.status!==0&&data.buffer.byteLength))return r.fail();
      clearTimeout(r.timer);
      r.data=data;
      r.state=3;
    };
  }catch(e){r.fail();}
});
EM_JS(int, caors_bg_state, (const void* id), {return Module['caorsBackground'].get(id)?.state ?? -1;});
EM_JS(void, caors_bg_send, (void* id,unsigned ticket,unsigned op,const void* src,unsigned n,unsigned limit), {
  const r=Module['caorsBackground'].get(id);
  if(!r||r.state!==1)return;
  try{
    const buffer=HEAPU8.slice(src>>>0,(src>>>0)+n).buffer;
    r.state=2;r.ticket=ticket>>>0;r.limit=limit;
    r.timer=setTimeout(r.fail,r.timeout);
    r.worker.postMessage({ticket:r.ticket,op:op>>>0,limit,buffer},[buffer]);
  }catch(e){r.fail();}
});
EM_JS(int, caors_bg_take, (void* id,void* dst,unsigned* info), {
  const r=Module['caorsBackground'].get(id);
  if(!r||r.state<0)return -1;
  if(r.state!==3)return 0;
  const {status,code,buffer}=r.data;
  if(dst)HEAPU8.set(new Uint8Array(buffer),dst>>>0);
  HEAPU32[info>>>2]=buffer.byteLength;
  HEAPU32[(info>>>2)+1]=code;
  r.state=1;r.data=null;
  return status+1;
});
EM_JS(void, caors_bg_stop, (void* id), {
  const registry=Module['caorsBackground'];
  registry.get(id)?.fail();
  registry.delete(id);
});
// clang-format on
