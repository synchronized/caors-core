// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

const { createHash } = require("node:crypto");
const http = require("node:http");
const fs = require("node:fs");
const path = require("node:path");
const { chromium } = require("playwright-core");
const root = path.resolve(process.argv[2]);
const server = http.createServer((request, response) => {
  const file = path.resolve(root, "." + new URL(request.url, "http://localhost").pathname);
  if (!file.startsWith(root + path.sep)) { response.writeHead(403).end(); return; }
  fs.readFile(file, (error, bytes) => {
    if (error) { response.writeHead(404).end(); return; }
    response.setHeader("Content-Type", file.endsWith(".wasm") ? "application/wasm" : file.endsWith(".js") ? "text/javascript" : "text/html");
    response.end(bytes);
  });
});
(async () => {
  let browser;
  try {
    await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
    browser = await chromium.launch({executablePath: process.env.CHROME_PATH || "/usr/bin/google-chrome", headless: true, args: ["--no-sandbox"]});
    console.log("Browser: " + await browser.version());
    const page = await browser.newPage();
    const errors = [];
    page.on("pageerror", error => errors.push(String(error)));
    if (process.argv[3] === "--background") {
      const workers = [];
      page.on("worker", worker => workers.push(new URL(worker.url()).pathname));
      await page.goto(`http://127.0.0.1:${server.address().port}/index.html`);
      await page.waitForFunction(() => /^(PASS|FAIL|TIMEOUT)$/.test(document.getElementById("result").textContent),
                                 null, {timeout: 30000});
      const status = await page.textContent("#result");
      if (status !== "PASS" || errors.length) {
        throw new Error([status, ...errors].join("\n"));
      }
      // 同目录实例一个，子目录有共享配置的两个实例、尾斜杠实例和摘要不匹配实例。
      const asset = workers.find(url => /^\/transforms\.[0-9a-f]{64}\.js$/.test(url));
      const mirror = workers.filter(url => /^\/workers\/mirror\.[0-9a-f]{64}\.js$/.test(url));
      if (mirror.length !== 1 || !asset || workers.filter(url => url === asset).length !== 1 ||
          workers.filter(url => url === "/workers" + asset).length !== 4) {
        throw new Error("Worker 部署路径不符 " + JSON.stringify(workers));
      }
      for (const url of [asset, "/workers" + asset, mirror[0]]) {
        const digest = createHash("sha256").update(fs.readFileSync(path.join(root, url))).digest("hex");
        if (!url.endsWith("." + digest + ".js")) throw new Error("Worker 内容与文件名不符 " + url);
      }
      console.log("后台计算安装包的混合操作、协程、故障与排空通过");
      return;
    }
    await page.addInitScript(() => localStorage.setItem("CAORS_WEB_PROBE", "storage"));
    await page.goto(`http://127.0.0.1:${server.address().port}/browser.html?CAORS_WEB_PROBE=url`);
    await page.waitForFunction(() => document.body.dataset.caorsStatus !== "pending", null, {timeout: 30000});
    if (await page.getAttribute("body", "data-caors-status") !== "passed" || errors.length) {
      const reason = await page.getAttribute("body", "data-caors-error");
      throw new Error([reason, ...errors].filter(Boolean).join("\n") || "protocol failed");
    }
    console.log("浏览器虚拟环境、定时推进、单线程作业图、协程恢复与关闭排空通过");
  } finally {
    if (browser) await browser.close();
    await new Promise(resolve => server.close(resolve));
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
