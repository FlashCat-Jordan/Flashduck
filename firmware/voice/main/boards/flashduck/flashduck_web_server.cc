#include "flashduck_web_server.h"

#include <cJSON.h>
#include <esp_log.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "flashduck_controller.h"
#include "wifi_manager.h"

#define TAG "FlashduckWeb"

namespace {

constexpr int kDefaultSpeed = 700;
constexpr int kDefaultHipOffset = 0;
constexpr int kDefaultHipAmp = 30;
constexpr int kDefaultFootAmp = 30;
constexpr int kDefaultPhase = 90;

const char kHtml[] = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>Flashduck 控制台</title>
<style>
  :root {
    --bg: #0b1220;
    --card: #141f31;
    --card2: #1b2a40;
    --text: #edf3fb;
    --muted: #93a6bf;
    --accent: #ffb300;
    --accent2: #ffd166;
    --line: rgba(255,255,255,.10);
    --good: #37d67a;
    --danger: #ff5c6c;
  }
  * { box-sizing: border-box; -webkit-tap-highlight-color: transparent; }
  body {
    margin: 0; padding: 18px 14px 40px;
    background: radial-gradient(1200px 600px at 50% -10%, #1a2b44 0%, var(--bg) 60%);
    color: var(--text);
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", "PingFang SC", "Microsoft YaHei", sans-serif;
  }
  .wrap { max-width: 720px; margin: 0 auto; }
  header { padding: 6px 4px 16px; }
  h1 { margin: 0; font-size: 24px; letter-spacing: .5px; }
  h1 span { color: var(--accent); }
  .sub { color: var(--muted); margin-top: 8px; font-size: 13px; line-height: 1.6; }
  .card {
    background: linear-gradient(180deg, var(--card2), var(--card));
    border: 1px solid var(--line); border-radius: 18px;
    padding: 16px 16px 12px; margin: 12px 0;
    box-shadow: 0 10px 30px rgba(0,0,0,.25);
  }
  .row { display: flex; justify-content: space-between; align-items: baseline; gap: 12px; }
  .label { font-size: 16px; font-weight: 650; }
  .value { color: var(--accent); font-size: 18px; font-weight: 750; font-variant-numeric: tabular-nums; }
  .hint { color: var(--muted); font-size: 12.5px; line-height: 1.55; margin: 6px 0 10px; }
  input[type=range] {
    -webkit-appearance: none; appearance: none;
    width: 100%; height: 38px; background: transparent; margin: 0; padding: 0;
  }
  input[type=range]::-webkit-slider-runnable-track {
    height: 10px; border-radius: 99px;
    background: linear-gradient(90deg, var(--accent) 0%, var(--accent) var(--pct, 50%), #26364e var(--pct, 50%), #26364e 100%);
    border: 1px solid rgba(255,255,255,.08);
  }
  input[type=range]::-webkit-slider-thumb {
    -webkit-appearance: none; width: 30px; height: 30px; border-radius: 50%;
    background: #fff; border: 5px solid var(--accent); margin-top: -11px;
    box-shadow: 0 3px 12px rgba(0,0,0,.45);
  }
  input[type=range]::-moz-range-track { height: 10px; border-radius: 99px; background: #26364e; }
  input[type=range]::-moz-range-progress { height: 10px; border-radius: 99px; background: var(--accent); }
  input[type=range]::-moz-range-thumb { width: 22px; height: 22px; border-radius: 50%; background: #fff; border: 5px solid var(--accent); }
  .actions { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 16px; }
  .sec { margin: 24px 4px 8px; font-size: 14px; font-weight: 800; color: var(--accent2); letter-spacing: .6px; }
  .pad { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 10px; }
  .pad .wide { grid-column: 1 / -1; }
  .acts { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 9px; }
  .acts button { padding: 13px 6px; font-size: 13.5px; font-weight: 700; }
  .joywrap { display: flex; flex-direction: column; align-items: center; }
  .joy { position: relative; width: min(68vw, 280px); aspect-ratio: 1; border-radius: 50%;
         background: radial-gradient(circle at 50% 35%, #23354f, #121c2c 65%);
         border: 1px solid var(--line); touch-action: none; user-select: none;
         box-shadow: inset 0 0 40px rgba(0,0,0,.55); }
  .knob { position: absolute; left: 50%; top: 50%; width: 72px; height: 72px; border-radius: 50%;
          background: radial-gradient(circle at 40% 30%, #7db4ff, #2f6fd0);
          transform: translate(-50%, -50%); box-shadow: 0 8px 24px rgba(0,0,0,.5);
          transition: transform .03s linear; }
  .joy-a { position: absolute; color: var(--muted); font-size: 15px; font-weight: 800; }
  .a-up { top: 8px; left: 50%; transform: translateX(-50%); }
  .a-down { bottom: 8px; left: 50%; transform: translateX(-50%); }
  .a-left { left: 10px; top: 50%; transform: translateY(-50%); }
  .a-right { right: 10px; top: 50%; transform: translateY(-50%); }
  #tapSteps { width: 78px; padding: 8px 10px; border-radius: 12px; border: 1px solid var(--line);
              background: #0f1826; color: var(--text); font-size: 16px; font-weight: 750;
              text-align: center; }
  button {
    border: 0; border-radius: 14px; padding: 15px 12px; font-size: 15px; font-weight: 750;
    color: #10151f; background: var(--accent); cursor: pointer; transition: transform .06s ease, opacity .15s ease;
  }
  button:active { transform: scale(.985); }
  button:disabled { opacity: .35; cursor: not-allowed; }
  button.secondary { background: #6ea8ff; color: #07101d; }
  button.danger { background: var(--danger); color: #fff; }
  button.ghost { background: #223149; color: var(--text); border: 1px solid var(--line); }
  button.save { width: 100%; margin-top: 16px; background: var(--good); color: #06150b; }
  .status {
    margin-top: 14px; padding: 12px 14px; border-radius: 14px;
    background: rgba(255,255,255,.04); border: 1px solid var(--line);
    color: var(--muted); font-size: 13px; line-height: 1.5;
  }
  .status b { color: var(--good); }
  .summary { color: var(--muted); font-size: 12px; margin-top: 10px; line-height: 1.6; }
  details { margin-top: 16px; color: var(--muted); font-size: 13px; line-height: 1.65; }
  details summary { color: var(--text); font-weight: 650; cursor: pointer; padding: 8px 0; }
  .note { color: var(--muted); font-size: 12px; margin: 10px 4px 0; line-height: 1.6; }
  @media (max-width: 380px) { .actions { grid-template-columns: 1fr; } .pad, .acts { grid-template-columns: 1fr 1fr; } }
</style>
</head>
<body>
<div class="wrap">
  <header>
    <h1>Flashduck <span>控制台</span></h1>
    <div class="sub">遥控走路、点按钮触发已知动作，或微调步态参数。动作按队列顺序执行；走路/转身使用机器人保存的默认步态。</div>
  </header>

  <div class="sec">遥控器</div>
  <div class="card">
    <div class="joywrap">
      <div id="joyPad" class="joy">
        <span class="joy-a a-up">▲</span><span class="joy-a a-down">▼</span>
        <span class="joy-a a-left">◀</span><span class="joy-a a-right">▶</span>
        <div id="joyKnob" class="knob"></div>
      </div>
      <div class="hint" style="text-align:center;margin-top:12px"><b>按住摇杆</b>：上下=前进/后退，左右=左转/右转；<b>松手自动停</b>。</div>
    </div>
    <div class="row" style="margin-top:16px">
      <div class="label">点按步数</div>
      <div class="value"><input id="tapSteps" type="number" min="1" max="10" value="2" inputmode="numeric"></div>
    </div>
    <div class="pad">
      <button class="ghost" onclick="drive('turn', 1)">◀ 左转</button>
      <button class="ghost" onclick="drive('walk', 1)">▲ 前进</button>
      <button class="ghost" onclick="drive('turn', -1)">右转 ▶</button>
      <button class="ghost" onclick="drive('walk', -1)">▼ 后退</button>
      <button class="danger wide" onclick="stopWalk()">■ 停止 / 回正</button>
    </div>
    <div class="hint" style="margin-top:12px">摇杆按住会一直走，适合连续遥控；点方向键按「点按步数」走固定步数。走路/转身使用下方保存的默认步态。</div>
  </div>

  <div class="sec">动作</div>
  <div class="card">
    <div class="acts">
      <button class="ghost" onclick="act('jump')">跳一下</button>
      <button class="ghost" onclick="act('swing')">左右摇摆</button>
      <button class="ghost" onclick="act('updown')">蹲一蹲</button>
      <button class="ghost" onclick="act('happy_waddle')">开心走两步</button>
      <button class="ghost" onclick="act('dance')">跳个鸭舞</button>
      <button class="ghost" onclick="act('stretch')">伸懒腰</button>
      <button class="ghost" onclick="act('peck')">啄一啄</button>
      <button class="ghost" onclick="act('sit')">坐下</button>
      <button class="ghost" onclick="act('home')">站起来 / 回正</button>
      <button class="ghost" onclick="act('head_turn', {direction: 1})">向左看</button>
      <button class="ghost" onclick="act('head_turn', {direction: -1})">向右看</button>
      <button class="ghost" onclick="act('head_turn', {direction: 0})">头回正</button>
      <button class="ghost" onclick="act('head_shake')">摇摇头</button>
      <button class="ghost" onclick="act('look_around')">环顾四周</button>
      <button class="ghost" onclick="act('quack')">叫两声</button>
      <button class="ghost" onclick="act('chatter')">咂咂嘴</button>
      <button class="ghost" onclick="act('curious')">好奇看看</button>
      <button class="ghost" onclick="act('preen')">理理毛</button>
      <button class="ghost" onclick="act('yawn')">打个哈欠</button>
      <button class="ghost" onclick="act('sleepy')">困了</button>
    </div>
    <div class="hint" style="margin-top:12px">动作按顺序排队；走路/做动作时点“停止 / 回正”可以立刻收住。脖子/嘴巴动作需要摄像头版（带脖子+嘴巴舵机）。</div>
  </div>

  <div class="sec">步态微调（进阶）</div>

  <div class="card">
    <div class="row"><div class="label">双脚内收</div><div class="value"><span id="hip_offset_v">0</span>°</div></div>
    <div class="hint">让两只脚往身体中间收，收窄支撑面。0° 是官方默认；脚碰脚就减小。</div>
    <input id="hip_offset" type="range" min="0" max="25" step="1" value="0">
  </div>

  <div class="card">
    <div class="row"><div class="label">身体左右摆幅</div><div class="value"><span id="hip_amp_v">30</span>°</div></div>
    <div class="hint">髋部左右换重心的幅度。摆动脚抬不起来就加大；身体晃太厉害/舵机吃力就减小。</div>
    <input id="hip_amp" type="range" min="15" max="50" step="1" value="30">
  </div>

  <div class="card">
    <div class="row"><div class="label">脚踝摆幅 / 步幅</div><div class="value"><span id="foot_amp_v">29</span>°</div></div>
    <div class="hint">决定一步迈多大。脚打滑、拍地、顶限位就减小。</div>
    <input id="foot_amp" type="range" min="15" max="50" step="1" value="29">
  </div>

  <div class="card">
    <div class="row"><div class="label">抬脚时序</div><div class="value"><span id="phase_deg_v">108</span>°</div></div>
    <div class="hint">108° 是当前默认（官方套件原版为 90°）。让脚先抬起再往前推；顶限位就减小。</div>
    <input id="phase_deg" type="range" min="60" max="120" step="1" value="108">
  </div>

  <div class="card">
    <div class="row"><div class="label">每一步时间</div><div class="value"><span id="speed_v">700</span> ms</div></div>
    <div class="hint">当前默认 700ms，数值越大越慢；如果舵机发热、抖动或低电量掉步，再放慢到 800ms。</div>
    <input id="speed" type="range" min="400" max="2000" step="50" value="700">
  </div>

  <div class="card">
    <div class="row"><div class="label">走路时脖子摆动</div><div class="value"><span id="head_swing_v">3</span>°</div></div>
    <div class="hint">3° 是当前默认；0 表示走路时不摆头，想让鸭子边走边看可以加到 10~25°。</div>
    <input id="head_swing" type="range" min="0" max="90" step="1" value="3">
  </div>

  <button class="save" onclick="saveDefaults()">保存为默认（写入机器人）</button>

  <div class="actions">
    <button id="forward" onclick="testWalk(1)">向前走 5 步</button>
    <button id="backward" class="secondary" onclick="testWalk(-1)">向后走 5 步</button>
    <button id="stop" class="danger" onclick="stopWalk()">停止 / 回正</button>
    <button class="ghost" onclick="resetDefaults()">恢复官方默认</button>
  </div>

  <div id="status" class="status">正在读取机器人保存的默认参数…</div>
  <div id="summary" class="summary"></div>

  <details>
    <summary>每个参数到底在调什么？</summary>
    <p><b>双脚内收</b>：把脚往身体中间收。腿间距越宽，越需要一点内收，否则两只脚都吃地，只能蹭。</p>
    <p><b>身体左右摆幅</b>：让身体把重心移到支撑脚上方。抬不起脚就加，晃得太厉害就减。</p>
    <p><b>脚踝摆幅</b>：真正决定步幅。太大反而打滑，先保证脚能干净离地。</p>
    <p><b>抬脚时序</b>：髋和脚的配合时机。108° 是当前默认，官方套件原版 90°。</p>
    <p><b>每一步时间</b>：一步走多久。宽站距需要更多换重心时间，所以先慢后快。</p>
    <p><b>脖子摆动</b>：只影响走路时的头部动作，不影响腿。</p>
  </details>
  <div class="note">这是局域网页面，仅在机器人当前 WiFi 内可访问。遥控/动作和语音指令走同一个动作队列；调参只影响下一次「试走」或保存后的默认值。</div>
</div>

<script>
const FALLBACK = { hip_offset: 0, hip_amp: 30, foot_amp: 29, phase_deg: 108, speed: 700, head_swing: 3 };
const ORIGINAL = { hip_offset: 0, hip_amp: 30, foot_amp: 29, phase_deg: 108, speed: 700, head_swing: 3 };
const KEYS = Object.keys(FALLBACK);
let busy = false;

function $(id) { return document.getElementById(id); }

function readParams() {
  const p = {};
  for (const k of KEYS) p[k] = Number($(k).value);
  return p;
}

function applyParams(p) {
  for (const k of KEYS) if (p[k] !== undefined) $(k).value = p[k];
  paint();
}

function paint() {
  const p = readParams();
  for (const k of KEYS) {
    const el = $(k);
    $(k + '_v').textContent = p[k];
    const pct = ((Number(el.value) - Number(el.min)) / (Number(el.max) - Number(el.min))) * 100;
    el.style.setProperty('--pct', pct + '%');
  }
  $('summary').textContent =
    `当前参数：内收 ${p.hip_offset}° · 摆幅 ${p.hip_amp}° · 步幅 ${p.foot_amp}° · 时序 ${p.phase_deg}° · 周期 ${p.speed}ms · 摆头 ${p.head_swing}°`;
}

function setButtons(enabled) {
  for (const id of ['forward', 'backward']) $(id).disabled = !enabled;
  $('stop').disabled = false;
}

function setStatus(text) { $('status').innerHTML = text; }

async function loadDefaults() {
  try {
    const res = await fetch('/api/gait', { cache: 'no-store' });
    const data = await res.json();
    if (data.ok && data.gait) {
      applyParams(data.gait);
      setStatus('<b>已载入机器人保存的默认参数。</b>可以直接测试，或修改后点“保存为默认”。');
    } else {
      applyParams(FALLBACK);
      setStatus('<b>机器人尚未返回默认参数，先用推荐值。</b>');
    }
  } catch (e) {
    applyParams(FALLBACK);
    setStatus('<b>未读取到默认参数，先用推荐值。</b>检查手机是否还连着机器人 WiFi。');
  }
}

async function testWalk(direction) {
  if (busy) return;
  const p = readParams();
  busy = true;
  setButtons(false);
  setStatus(`<b>正在${direction > 0 ? '向前' : '向后'}走 5 步…</b> 周期 ${p.speed}ms · 内收 ${p.hip_offset}° · 摆幅 ${p.hip_amp}° · 步幅 ${p.foot_amp}°`);
  try {
    const res = await fetch('/api/walk', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(Object.assign({}, p, { direction: direction, steps: 5 }))
    });
    const data = await res.json();
    if (!data.ok) throw new Error(data.error || 'robot rejected');
    setStatus(`<b>已发送：${direction > 0 ? '前进' : '后退'} 5 步</b>。观察脚是否离地、是否打滑；走完后可以马上改参数再试。`);
  } catch (e) {
    setStatus('<b>发送失败：</b>' + e.message + '。检查页面是否仍连着机器人 WiFi。');
  }
  setTimeout(() => { busy = false; setButtons(true); pollStatus(); }, Math.max(3500, p.speed * 5 + 2500));
}

const ACTION_LABEL = {
  walk: '走路', turn: '转身', jump: '跳一下', swing: '左右摇摆', updown: '蹲一蹲',
  sit: '坐下', home: '站起来', happy_waddle: '开心走两步', dance: '跳个鸭舞', stretch: '伸懒腰',
  peck: '啄一啄', head_turn: '转头', head_shake: '摇摇头', look_around: '环顾四周',
  quack: '叫两声', chatter: '咂咂嘴', curious: '好奇看看', preen: '理理毛', yawn: '打了个哈欠',
  sleepy: '困了'
};
let actBusy = false;

async function sendAction(name, extra) {
  if (actBusy) return;
  actBusy = true;
  const body = Object.assign({ action: name, steps: 2, speed: 700, direction: 1, amount: 30 }, extra || {});
  setStatus('<b>正在下发：' + (ACTION_LABEL[name] || name) + '…</b>');
  try {
    const res = await fetch('/api/action', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body)
    });
    const data = await res.json().catch(() => ({}));
    if (!res.ok || !data.ok) throw new Error(data.error || ('HTTP ' + res.status));
    setStatus('<b>已下发：' + (ACTION_LABEL[name] || name) + '</b>。看它动作有没有被卡住，需要收住就点「停止 / 回正」。');
  } catch (e) {
    setStatus('<b>下发失败：</b>' + e.message + '。检查页面是否仍连着机器人 WiFi。');
  }
  setTimeout(() => { actBusy = false; }, 500);
}

function tapSteps() {
  const el = $('tapSteps');
  const n = Number(el ? el.value : 2);
  return Math.min(10, Math.max(1, Math.round(n) || 2));
}

function drive(action, direction) {
  sendAction(action, { direction: direction, steps: action === 'turn' ? 1 : tapSteps() });
}

// ---- 摇杆：按住连续走，松手停 ----
const joyPad = $('joyPad');
const joyKnob = $('joyKnob');
let joyPointer = null;
let joyActive = '';

function joyFetch(body) {
  fetch('/api/drive', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(body)
  }).catch(() => {});
}

function joyStop() {
  if (!joyActive) { return; }
  joyActive = '';
  joyFetch({ on: false });
  setStatus('<b>摇杆已松开，停止。</b>');
}

function joyHandle(ev) {
  const r = joyPad.getBoundingClientRect();
  const max = r.width / 2 - 14;
  let dx = ev.clientX - (r.left + r.width / 2);
  let dy = ev.clientY - (r.top + r.height / 2);
  const len = Math.hypot(dx, dy);
  if (len > max) { dx = dx / len * max; dy = dy / len * max; }
  joyKnob.style.transform = `translate(calc(-50% + ${dx}px), calc(-50% + ${dy}px))`;
  const dead = max * 0.22;
  let mode = '';
  let dir = 1;
  if (Math.abs(dy) > dead && Math.abs(dy) >= Math.abs(dx)) {
    mode = 'walk';
    dir = dy < 0 ? 1 : -1;
  } else if (Math.abs(dx) > dead) {
    mode = 'turn';
    dir = dx < 0 ? 1 : -1;
  }
  const key = mode ? mode + dir : '';
  if (key === joyActive) { return; }
  if (!key) { joyStop(); return; }
  joyActive = key;
  joyFetch({ mode: mode, direction: dir, on: true });
  setStatus('<b>摇杆：' + (mode === 'walk' ? (dir > 0 ? '前进中' : '后退中') : (dir > 0 ? '左转中' : '右转中')) + '…</b>');
}

if (joyPad) {
  joyPad.addEventListener('pointerdown', (e) => {
    joyPointer = e.pointerId;
    joyPad.setPointerCapture(e.pointerId);
    joyHandle(e);
  });
  joyPad.addEventListener('pointermove', (e) => {
    if (e.pointerId === joyPointer) { joyHandle(e); }
  });
  const joyEnd = (e) => {
    if (joyPointer !== null && e.pointerId === joyPointer) {
      joyPointer = null;
      joyKnob.style.transform = 'translate(-50%, -50%)';
      joyStop();
    }
  };
  joyPad.addEventListener('pointerup', joyEnd);
  joyPad.addEventListener('pointercancel', joyEnd);
  window.addEventListener('blur', () => {
    if (joyPointer !== null) {
      joyPointer = null;
      joyKnob.style.transform = 'translate(-50%, -50%)';
      joyStop();
    }
  });
}

function act(name, extra) {
  sendAction(name, extra);
}

async function stopWalk() {
  try {
    await fetch('/api/stop', { method: 'POST' });
    setStatus('<b>已发送停止/回正。</b>');
    busy = false;
    setButtons(true);
  } catch (e) {
    setStatus('<b>停止失败：</b>' + e.message);
  }
}

async function saveDefaults() {
  const p = readParams();
  setStatus('正在写入机器人 NVS…');
  try {
    const res = await fetch('/api/save', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(p)
    });
    const data = await res.json();
    if (!data.ok) throw new Error(data.error || 'save failed');
    if (data.gait) applyParams(data.gait);
    setStatus('<b>已保存为默认。</b>语音 walk 和下次打开页面都会使用这组参数。');
  } catch (e) {
    setStatus('<b>保存失败：</b>' + e.message);
  }
}

function resetDefaults() {
  applyParams(ORIGINAL);
  setStatus('已填入官方默认参数；如果要永久使用，点“保存为默认”。');
}

async function pollStatus() {
  try {
    const res = await fetch('/api/status', { cache: 'no-store' });
    const data = await res.json();
    if (!data.moving && busy) {
      busy = false;
      setButtons(true);
      setStatus('<b>动作完成。</b>可以调整参数，再点测试走 5 步。');
    }
  } catch (e) {}
}

for (const k of KEYS) {
  $(k).addEventListener('input', paint);
}
loadDefaults();
setInterval(pollStatus, 1200);
</script>
</body>
</html>)HTML";

esp_err_t SendJson(httpd_req_t* req, const char* json) {
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

esp_err_t SendError(httpd_req_t* req, const char* error) {
    char body[160];
    std::snprintf(body, sizeof(body), "{\"ok\":false,\"error\":\"%s\"}", error);
    httpd_resp_set_status(req, "400 Bad Request");
    return SendJson(req, body);
}

int JsonInt(const cJSON* root, const char* key, int fallback) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(root, key);
    return cJSON_IsNumber(item) ? item->valueint : fallback;
}

esp_err_t RootHandler(httpd_req_t* req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, kHtml, HTTPD_RESP_USE_STRLEN);
}

esp_err_t WalkHandler(httpd_req_t* req) {
    char body[512];
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        return SendError(req, "empty body");
    }
    body[len] = '\0';

    cJSON* root = cJSON_Parse(body);
    if (root == nullptr) {
        return SendError(req, "invalid json");
    }

    const auto defaults = FlashduckGetGaitDefaults();
    int direction = JsonInt(root, "direction", 1);
    int steps = JsonInt(root, "steps", 5);
    int speed = JsonInt(root, "speed", defaults.speed);
    int hip_offset = JsonInt(root, "hip_offset", defaults.hip_offset);
    int hip_amp = JsonInt(root, "hip_amp", defaults.hip_amp);
    int foot_amp = JsonInt(root, "foot_amp", defaults.foot_amp);
    int phase_deg = JsonInt(root, "phase_deg", defaults.phase_deg);
    int head_swing = JsonInt(root, "head_swing", defaults.head_swing);
    cJSON_Delete(root);

    FlashduckStartWalk(steps, speed, direction, hip_offset, hip_amp, foot_amp, phase_deg,
                       head_swing);

    char response[128];
    std::snprintf(response, sizeof(response),
                  "{\"ok\":true,\"steps\":%d,\"direction\":%d}", steps, direction);
    return SendJson(req, response);
}

esp_err_t StopHandler(httpd_req_t* req) {
    FlashduckStop();
    return SendJson(req, "{\"ok\":true}");
}

esp_err_t StatusHandler(httpd_req_t* req) {
    return SendJson(req, FlashduckIsMoving() ? "{\"moving\":true}" : "{\"moving\":false}");
}

// 摇杆：{"mode":"walk|turn","direction":1,"on":true|false}
esp_err_t DriveHandler(httpd_req_t* req) {
    char body[192];
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        return SendError(req, "empty body");
    }
    body[len] = '\0';

    cJSON* root = cJSON_Parse(body);
    if (root == nullptr) {
        return SendError(req, "invalid json");
    }

    const cJSON* on_item = cJSON_GetObjectItemCaseSensitive(root, "on");
    const bool on = cJSON_IsBool(on_item) ? cJSON_IsTrue(on_item) : true;
    if (!on) {
        cJSON_Delete(root);
        FlashduckStopDrive();
        return SendJson(req, "{\"ok\":true}");
    }

    const cJSON* mode_item = cJSON_GetObjectItemCaseSensitive(root, "mode");
    std::string mode = cJSON_IsString(mode_item) ? mode_item->valuestring : "";
    int direction = JsonInt(root, "direction", 1);
    cJSON_Delete(root);

    if (mode == "walk") {
        FlashduckSetDrive(1, direction);
    } else if (mode == "turn") {
        FlashduckSetDrive(2, direction);
    } else {
        return SendError(req, "unknown drive mode");
    }
    return SendJson(req, "{\"ok\":true}");
}

// 遥控/动作按钮：{"action":"walk|turn|jump|...","steps":2,"speed":700,"direction":1,"amount":30}
esp_err_t ActionHandler(httpd_req_t* req) {
    char body[256];
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        return SendError(req, "empty body");
    }
    body[len] = '\0';

    cJSON* root = cJSON_Parse(body);
    if (root == nullptr) {
        return SendError(req, "invalid json");
    }

    const cJSON* action_item = cJSON_GetObjectItemCaseSensitive(root, "action");
    std::string action = cJSON_IsString(action_item) ? action_item->valuestring : "";
    int steps = JsonInt(root, "steps", 2);
    int speed = JsonInt(root, "speed", 700);
    int direction = JsonInt(root, "direction", 1);
    int amount = JsonInt(root, "amount", 30);
    cJSON_Delete(root);

    if (action.empty() ||
        !FlashduckRunNamedAction(action.c_str(), steps, speed, direction, amount)) {
        return SendError(req, "unknown action");
    }
    return SendJson(req, "{\"ok\":true}");
}

void GaitToJson(char* out, size_t out_size, const FlashduckGaitParams& gait) {
    std::snprintf(out, out_size,
                  "{\"ok\":true,\"gait\":{\"hip_offset\":%d,\"hip_amp\":%d,\"foot_amp\":%d,"
                  "\"phase_deg\":%d,\"speed\":%d,\"head_swing\":%d}}",
                  gait.hip_offset, gait.hip_amp, gait.foot_amp, gait.phase_deg, gait.speed,
                  gait.head_swing);
}

esp_err_t GaitHandler(httpd_req_t* req) {
    char response[256];
    GaitToJson(response, sizeof(response), FlashduckGetGaitDefaults());
    return SendJson(req, response);
}

esp_err_t SaveHandler(httpd_req_t* req) {
    char body[512];
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        return SendError(req, "empty body");
    }
    body[len] = '\0';

    cJSON* root = cJSON_Parse(body);
    if (root == nullptr) {
        return SendError(req, "invalid json");
    }

    FlashduckGaitParams gait = FlashduckGetGaitDefaults();
    gait.hip_offset = JsonInt(root, "hip_offset", gait.hip_offset);
    gait.hip_amp = JsonInt(root, "hip_amp", gait.hip_amp);
    gait.foot_amp = JsonInt(root, "foot_amp", gait.foot_amp);
    gait.phase_deg = JsonInt(root, "phase_deg", gait.phase_deg);
    gait.speed = JsonInt(root, "speed", gait.speed);
    gait.head_swing = JsonInt(root, "head_swing", gait.head_swing);
    cJSON_Delete(root);

    FlashduckSaveGaitDefaults(gait);

    char response[256];
    GaitToJson(response, sizeof(response), FlashduckGetGaitDefaults());
    return SendJson(req, response);
}

}  // namespace

bool FlashduckWebServer::Start() {
    if (server_ != nullptr) {
        return true;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 10;
    config.lru_purge_enable = true;
    config.stack_size = 8192;
    config.server_port = 80;
    // The provisioning portal owns the default HTTPD control port. Give the
    // tuning console its own control socket so the fallback to 8080 can still
    // bind when 80 is taken.
    config.ctrl_port = 32770;

    esp_err_t err = httpd_start(&server_, &config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "端口 80 启动失败 (%s)，改用 8080", esp_err_to_name(err));
        config.server_port = 8080;
        err = httpd_start(&server_, &config);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "调参页面 HTTP 服务启动失败: %s", esp_err_to_name(err));
        server_ = nullptr;
        return false;
    }
    port_ = config.server_port;

    httpd_uri_t root = {};
    root.uri = "/";
    root.method = HTTP_GET;
    root.handler = RootHandler;
    root.user_ctx = this;

    httpd_uri_t walk = {};
    walk.uri = "/api/walk";
    walk.method = HTTP_POST;
    walk.handler = WalkHandler;
    walk.user_ctx = this;

    httpd_uri_t stop = {};
    stop.uri = "/api/stop";
    stop.method = HTTP_POST;
    stop.handler = StopHandler;
    stop.user_ctx = this;

    httpd_uri_t status = {};
    status.uri = "/api/status";
    status.method = HTTP_GET;
    status.handler = StatusHandler;
    status.user_ctx = this;

    httpd_uri_t gait = {};
    gait.uri = "/api/gait";
    gait.method = HTTP_GET;
    gait.handler = GaitHandler;
    gait.user_ctx = this;

    httpd_uri_t save = {};
    save.uri = "/api/save";
    save.method = HTTP_POST;
    save.handler = SaveHandler;
    save.user_ctx = this;

    httpd_uri_t action = {};
    action.uri = "/api/action";
    action.method = HTTP_POST;
    action.handler = ActionHandler;
    action.user_ctx = this;

    httpd_uri_t drive = {};
    drive.uri = "/api/drive";
    drive.method = HTTP_POST;
    drive.handler = DriveHandler;
    drive.user_ctx = this;

    if (httpd_register_uri_handler(server_, &root) != ESP_OK ||
        httpd_register_uri_handler(server_, &walk) != ESP_OK ||
        httpd_register_uri_handler(server_, &stop) != ESP_OK ||
        httpd_register_uri_handler(server_, &status) != ESP_OK ||
        httpd_register_uri_handler(server_, &gait) != ESP_OK ||
        httpd_register_uri_handler(server_, &save) != ESP_OK ||
        httpd_register_uri_handler(server_, &action) != ESP_OK ||
        httpd_register_uri_handler(server_, &drive) != ESP_OK) {
        ESP_LOGE(TAG, "调参页面 URI 注册失败");
        httpd_stop(server_);
        server_ = nullptr;
        return false;
    }

    std::string ip = WifiManager::GetInstance().GetIpAddress();
    if (ip.empty()) {
        ESP_LOGW(TAG, "调参页面已启动，但尚未获取 IP；端口 %d", port_);
    } else {
        ESP_LOGI(TAG, "Flashduck 调参页面: http://%s%s/", ip.c_str(),
                 port_ == 80 ? "" : ":8080");
    }
    return true;
}

void FlashduckWebServer::Stop() {
    if (server_ == nullptr) {
        return;
    }
    ESP_LOGI(TAG, "停止调参页面 HTTP 服务（端口 %d）", port_);
    httpd_stop(server_);
    server_ = nullptr;
    port_ = 0;
}
