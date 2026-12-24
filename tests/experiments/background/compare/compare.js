// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 从静态 HTTP 站点打开 index.html。仅在测试页捕获新建的 Worker，用消息事件驱动宿主轮询。
function receive(worker) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(Error('Worker 超时')), 15000);
    worker.addEventListener('message', e => {
      clearTimeout(timer);
      resolve(e.data);
    }, {once:true});
  });
}

async function png(size) {
  const c = document.createElement('canvas');
  c.width = c.height = size;
  const ctx = c.getContext('2d'), image = ctx.createImageData(size, size);
  for (let i = 0; i < image.data.length; i += 4) {
    const x = i >> 2, y = Math.floor(x / size);
    image.data.set([x & 255, y & 255, (x ^ y) & 255, 255], i);
  }
  ctx.putImageData(image, 0, 0);
  return new Uint8Array(await (await new Promise(resolve => c.toBlob(resolve))).arrayBuffer());
}

async function compare() {
  const ref = await createReference(), host = await createHost();
  const result = {browser:navigator.userAgent, isolated:crossOriginIsolated};
  for (const size of [1024, 2048, 4096]) {
    const input = await png(size), n = 4 * size * size;
    const src = ref._malloc(input.length + 12);
    ref.HEAPU8.set(input, src + 12);
    const expected = ref._stbi_load_from_memory(src + 12, input.length, src, src + 4, src + 8, 4);
    if (!expected) throw Error('参考解码失败');
    ref._free(src);
    const samples = result[size] = {bytes:input.length, dedicated:[], bridge:[]};
    let worker;
    const original = window.Worker;
    window.Worker = class extends original {
      constructor(...args) { super(...args); worker = this; }
    };
    const open = performance.now();
    try { host._open_bridge(); } finally { window.Worker = original; }
    await receive(worker);
    samples.init = performance.now() - open;
    const dedicated = new Worker('dedicated.js');
    const source = host._malloc(input.length);
    host.HEAPU8.set(input, source);
    // 相同起点为已持有的压缩字节。计时结束于像素进入主 Wasm 堆，比较和释放不计时。
    for (let i = 0; i <= 30; ++i) {
      for (const mode of i % 2 ? ['bridge','dedicated'] : ['dedicated','bridge']) {
        const common = mode === 'bridge';
        if (common) host.HEAPU8.set(input, host._prepare(input.length));
        const start = performance.now();
        const message = receive(common ? worker : dedicated);
        if (common) {
          if (!host._start_decode(n)) throw Error('未接纳');
        } else {
          const b = host.HEAPU8.slice(source, source + input.length);
          dedicated.postMessage(b, [b.buffer]);
        }
        const reply = await message;
        const received = performance.now();
        let pointer;
        if (common) {
          pointer = host._finish_decode(n);
        } else {
          if (reply.width !== size || reply.height !== size || reply.bytes.length !== n)
            throw Error('尺寸不符');
          pointer = host._malloc(n);
          host.HEAPU8.set(reply.bytes, pointer);
        }
        const end = performance.now();
        samples[mode].push([end - start, end - received]);
        if (!pointer) throw Error('无有效结果');
        const a = ref.HEAPU8, b = host.HEAPU8;
        for (let j = 0; j < n; ++j)
          if (a[expected + j] !== b[pointer + j]) throw Error('像素不一致');
        if (common) {
          if (!host._release_reply()) throw Error('额度未归零');
        } else host._free(pointer);
      }
    }
    // 截断输入和不足的输出上限必须以失败结算，不能泄漏额度。
    for (const [data, limit] of [[input.slice(0, 8), n], [input, n - 1]]) {
      host.HEAPU8.set(data, host._prepare(data.length));
      const message = receive(worker);
      if (!host._start_decode(limit)) throw Error('未接纳异常样本');
      await message;
      if (host._finish_decode(limit) || !host._release_reply()) throw Error('错误路径失败');
    }
    dedicated.terminate();
    host._close_bridge();
    host._free(source);
    ref._free(expected);
  }
  return result;
}
compare().catch(e => ({error:String(e)})).then(data => {
  document.getElementById('report').textContent = JSON.stringify(data);
});
