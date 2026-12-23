#pragma GCC optimize("O3")
#define ETH_PHY_TYPE  ETH_PHY_LAN8720
#define ETH_PHY_ADDR  1
#define ETH_PHY_MDC   23
#define ETH_PHY_MDIO  18
#define ETH_PHY_POWER 16
#define ETH_CLK_MODE  ETH_CLOCK_GPIO0_IN

#include <Network.h>
#include <ETH.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_cpu.h>
#include <driver/gpio.h>

#define RESET_PIN GPIO_NUM_4
#define LED_PIN   GPIO_NUM_14

const char *DEF_SSID = "minh tấn", *DEF_PASS = "minhtan123456";
String apSsid, apPass;
WebServer server(80);
Preferences prefs;

const IPAddress localLanIp(192,168,1,51), gateway(192,168,1,1), subnet(255,255,255,0), m32Ip(192,168,1,50);
IPAddress pcIpM32, pcIpXAir;
uint16_t pcPortM32 = 0, pcPortXAir = 0, activeMixerPort = 10023;
bool hasPcM32 = false, hasPcXAir = false, is4FxMode = false, isSw = false, isLock = false, m32Alive = false;
bool hasSig[4] = {0}, isMuted[32] = {0}, wasRel[4][31] = {0};
volatile uint8_t activeMics = 4, sensLevel = 1, maxCutLevel = 2, micCh[4] = {1, 2, 3, 4};
volatile bool isBypass = false, ethOk = false, needFullSync = true, reqReset = false, reqCfgMixer = false;
volatile float c0Load = 0, c1Load = 0;

const float SENS[3] = {4.5f, 3.8f, 3.0f}, MAX_CUT[4] = {0.3f, 0.2f, 0.1f, 0.0f};
constexpr uint8_t RTA_BAND[100] = {
  1,1,1,1,2,2,2,3,3,3,4,4,4,4,5,5,5,6,6,6,7,7,7,7,8,8,8,9,9,9,10,10,10,10,11,11,11,12,12,12,
  13,13,13,13,14,14,14,15,15,15,16,16,16,16,17,17,17,18,18,18,19,19,19,19,20,20,20,21,21,21,
  22,22,22,22,23,23,23,24,24,24,25,25,25,25,26,26,26,27,27,27,28,28,28,28,29,29,29,30,30,31
};

WiFiUDP UdpRTA, UdpBrgLanM32, UdpBrgWifiM32, UdpBrgLanXAir, UdpBrgWifiXAir;
uint32_t tRenew = 0, tMute = 0, tSw = 0, tRel = 0, tLock = 0, tLastRx = 0, tPing = 0, tBgSync = 0, tBlink = 0;
uint32_t tCut[4][31] = {0}, holdDly[4][31];
uint8_t curIdx = 0, bgIdx = 0, bgBand = 0, lastRtaCh = 1, webRta[100] = {0};
uint8_t __attribute__((aligned(4))) rtaBuf[440], brgBuf[1472];
float geqGain[4][31];
char mixerModel[32] = "Đang dò tìm...", mixerFw[16] = "";

uint8_t pktMtr[24]    = {'/','m','e','t','e','r','s',0,',','s',0,0,'/','m','e','t','e','r','s','/','4',0,0,0};
uint8_t pktSrc[28]    = {'/','-','p','r','e','f','s','/','r','t','a','/','s','o','u','r','c','e',0,0,',','i',0,0,0,0,0,1};
uint8_t pktRtaPos[24] = {'/','-','p','r','e','f','s','/','r','t','a','/','p','o','s',0,',','i',0,0,0,0,0,1};
uint8_t pktGeq[24]    = {'/','f','x','/','5','/','p','a','r','/','0','1',0,0,0,0,',','f',0,0,0,0,0,0};
uint8_t pktMut[16]    = {'/','c','h','/','0','1','/','m','i','x','/','o','n',0,0,0};
uint8_t pktInfo[8]    = {'/','i','n','f','o',0,0,0};
uint8_t pktFxType[20] = {'/','f','x','/','5','/','t','y','p','e',0,0,',','i',0,0,0,0,0,0};
uint8_t pktFxIns[20]  = {'/','f','x','/','3','/','i','n','s',0,0,0,',','i',0,0,0,0,0,1};
uint8_t pktInsSel[28] = {'/','c','h','/','0','1','/','i','n','s','e','r','t','/','s','e','l',0,0,0,',','i',0,0,0,0,0,9};
uint8_t pktInsPos[28] = {'/','c','h','/','0','1','/','i','n','s','e','r','t','/','p','o','s',0,0,0,',','i',0,0,0,0,0,1};
uint8_t pktInsOn[24]  = {'/','c','h','/','0','1','/','i','n','s','e','r','t','/','o','n',0,0,0,0,',','i',0,0,0,0,0,1};

const char INDEX_HTML[] PROGMEM = R"=====(
<!DOCTYPE html><html lang="vi"><head><meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>MINH TẤN AUDIO</title><style>
*{box-sizing:border-box;font-family:system-ui,sans-serif}body{margin:0;background:#121417;color:#e4e6eb;display:flex;justify-content:center;padding:12px}
.card{width:100%;max-width:440px;background:#1c1f24;border-radius:14px;padding:16px}
h2{margin:0 0 10px;font-size:18px;text-align:center;color:#fff}
.box{background:#262a30;border-radius:9px;padding:8px 11px;font-size:12.5px;margin-bottom:8px}.row{display:flex;justify-content:space-between;align-items:center}
.wbar{background:#18222d;border:1px solid #00a8ff44;cursor:pointer}.pill{background:#2ecc7122;border:1px solid #2ecc7166;color:#2ecc71;padding:2px 7px;border-radius:10px;font-size:11px;font-weight:700}
.mb{background:#00a8ff1a;border:1px solid #00a8ff55;color:#38bdf8}.mb.off{background:#e74c3c1a;border-color:#e74c3c55;color:#ff7675}
.bar-bg{height:5px;background:#121417;border-radius:4px;overflow:hidden;margin-top:5px}.bar-fill{height:100%;background:#2ecc71;width:0%}
.dot{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:5px;background:#e74c3c}.ok{background:#2ecc71}
.rta{background:#15181c;border:1px solid #2e343d;border-radius:9px;padding:9px;margin-bottom:9px}
.badge{background:#00a8ff33;color:#38bdf8;border:1px solid #00a8ff66;padding:1px 6px;border-radius:4px;font-size:11px;font-weight:700}
canvas{width:100%;height:110px;display:block;border-radius:5px;background:#0e1013;margin-top:5px}
.fl{display:flex;justify-content:space-between;font-size:9.5px;color:#6c7582;margin-top:3px}
.byp{width:100%;padding:10px;border-radius:9px;border:2px solid #2ecc71;background:#2ecc7122;color:#2ecc71;font-size:13.5px;font-weight:700;cursor:pointer;margin-bottom:10px}
.byp.on{border-color:#f39c12;background:#f39c1222;color:#f39c12}
label{display:block;font-size:11px;color:#a0a6b1;margin-bottom:5px;font-weight:600}
.g4,.g3{display:grid;gap:6px;margin-bottom:9px}.g4{grid-template-columns:repeat(4,1fr)}.g3{grid-template-columns:repeat(3,1fr)}
.opt{padding:9px 0;border:2px solid #323740;border-radius:8px;background:#262a30;color:#fff;font-size:13px;font-weight:700;cursor:pointer}
.opt.act{border-color:#00a8ff;background:#00a8ff22;color:#00a8ff}
.cs{background:#262a30;border:1px solid #383e48;border-radius:7px;padding:5px;text-align:center}.cs span{display:block;font-size:10px;color:#8e96a4;margin-bottom:2px}
select{width:100%;background:#181b20;color:#fff;border:1px solid #3f4652;border-radius:5px;padding:4px;font-size:12px;font-weight:700;text-align:center}
.bcfg{width:100%;padding:11px;border:none;border-radius:9px;background:#00a8ff;color:#fff;font-size:13px;font-weight:700;cursor:pointer;margin-bottom:8px}.bcfg.warn{background:#e67e22}
.ag{display:grid;grid-template-columns:1fr 1fr;gap:8px}.btn{padding:10px;border:none;border-radius:9px;font-size:13px;font-weight:600;cursor:pointer;text-align:center;text-decoration:none}
.rst{background:#e74c3c;color:#fff}.ota{background:#323740;color:#e4e6eb}
.mbg{display:none;position:fixed;inset:0;background:#000b;z-index:9;justify-content:center;align-items:center;padding:14px}.mbg.show{display:flex}
.mod{width:100%;max-width:340px;background:#1c1f24;border:1px solid #323740;border-radius:12px;padding:16px}
.inp{width:100%;background:#121417;border:1px solid #3f4652;border-radius:7px;padding:9px;color:#fff;font-size:13.5px;margin-bottom:9px}
@media(min-width:820px){body{align-items:center}.card{max-width:940px;padding:22px}.mg{display:grid;grid-template-columns:1.15fr 1fr;gap:20px}.cl,.cr{display:flex;flex-direction:column}.rta{flex:1;display:flex;flex-direction:column;margin:0}canvas{flex:1;min-height:210px}.ag{margin-top:auto}}
</style></head><body><div class="card"><h2>MINH TẤN AUDIO</h2><div class="mg"><div class="cl">
<div class="box row wbar" onclick="iS.value=cs;iP.value=cp;wM.classList.add('show')"><span style="display:flex;align-items:center;gap:6px"><svg width="16" height="16" fill="#38bdf8" viewBox="0 0 24 24"><path d="M12 18c1.1 0 2 .9 2 2s-.9 2-2 2-2-.9-2-2 .9-2 2-2zm-4.9-2.3l1.4 1.4C9.4 16.4 10.6 16 12 16s2.6.4 3.5 1.1l1.4-1.4C15.6 14.6 13.9 14 12 14s-3.6.6-4.9 1.7zm-2.8-2.8l1.4 1.4C7.3 13 9.5 12 12 12s4.7 1 6.3 2.3l1.4-1.4C17.7 11.1 15 10 12 10s-5.7 1.1-7.7 2.9zM1.5 10l1.4 1.4C5.2 9.3 8.4 8 12 8s6.8 1.3 9.1 3.4L22.5 10C19.8 7.5 16.1 6 12 6S4.2 7.5 1.5 10z"/></svg><b id="wS" style="color:#fff">...</b></span><span><span class="pill" id="wC">0 thiết bị</span> <span style="color:#38bdf8;font-size:11px;font-weight:700">✎</span></span></div>
<div class="box row"><span><i id="dL" class="dot"></i>LAN</span><span><i id="dM" class="dot"></i>192.168.1.50</span></div>
<div class="box row mb off" id="mB"><span>Thiết bị: <b id="mN">Đang dò tìm...</b></span><span id="mF"></span></div>
<div class="box"><div class="row"><span>CPU ESP32</span><b id="cV" style="color:#2ecc71">0%</b></div><div class="bar-bg"><div class="bar-fill" id="cB"></div></div></div>
<div class="rta"><div class="row" style="font-size:11px;color:#a0a6b1;font-weight:600"><span>RTA &amp; GEQ (20Hz–20kHz)</span><span class="badge" id="rCh">CH 01</span></div><canvas id="cv" width="460" height="210"></canvas><div class="fl"><span>20Hz</span><span>100Hz</span><span>500Hz</span><span>2kHz</span><span>8kHz</span><span>20kHz</span></div></div>
</div><div class="cr">
<button class="byp" id="bB" onclick="sc('byp',byp?0:1)">CHỐNG HÚ: ĐANG BẬT</button>
<label>SỐ MICRO CHỐNG HÚ:</label><div class="g4"><button class="opt" id="m1" onclick="sc('mics',1)">1 Mic</button><button class="opt" id="m2" onclick="sc('mics',2)">2 Mic</button><button class="opt" id="m3" onclick="sc('mics',3)">3 Mic</button><button class="opt" id="m4" onclick="sc('mics',4)">4 Mic</button></div>
<div class="g4" id="cG"></div>
<label>ĐỘ NHẠY PHÁT HIỆN HÚ:</label><div class="g3"><button class="opt" id="s0" onclick="sc('sens',0)">Nhẹ</button><button class="opt" id="s1" onclick="sc('sens',1)">Chuẩn</button><button class="opt" id="s2" onclick="sc('sens',2)">Mạnh</button></div>
<label>CẮT SÂU TỐI ĐA (MAX CUT):</label><div class="g4"><button class="opt" id="c0" onclick="sc('cut',0)">-6dB</button><button class="opt" id="c1" onclick="sc('cut',1)">-9dB</button><button class="opt" id="c2" onclick="sc('cut',2)">-12dB</button><button class="opt" id="c3" onclick="sc('cut',3)">-15dB</button></div>
<div class="box" id="desc" style="font-size:11.5px;color:#cfd4dc">Đang tải...</div>
<button class="bcfg" id="bC" onclick="tCfg()">Cấu hình tự động Mixer (FX &amp; Insert)</button>
<div class="ag"><button class="btn rst" onclick="if(confirm('Reset toàn bộ GEQ về 0dB?'))fetch('/reset')">Reset GEQ</button><a class="btn ota" href="/update">Nạp OTA</a></div>
</div></div></div>
<div class="mbg" id="wM" onclick="if(event.target===this)wM.classList.remove('show')"><div class="mod">
<h3 style="margin:0 0 10px;font-size:15px;color:#fff">Cài đặt Bộ phát Wi-Fi</h3>
<label>TÊN WI-FI (SSID):</label><input class="inp" id="iS" maxlength="31">
<label>MẬT KHẨU (TỐI THIỂU 8 KÝ TỰ):</label><input class="inp" id="iP" type="password" maxlength="63">
<label style="display:flex;align-items:center;gap:6px;margin-bottom:10px;cursor:pointer"><input type="checkbox" onclick="iP.type=this.checked?'text':'password'"> Hiện mật khẩu</label>
<div class="ag"><button class="btn ota" onclick="wM.classList.remove('show')">Hủy</button><button class="btn" style="background:#00a8ff;color:#fff" onclick="svW()">Lưu &amp; Khởi động lại</button></div>
</div></div><script>
let byp=0,mCh=32,chs=[1,2,3,4],tc=0,tt=null,cs='',cp='',lM=0,lF=null,lC=0;
const fx8=["FX5 L","FX5 R","FX6 L","FX6 R"],fx4=["FX3 L","FX3 R","FX4 L","FX4 R"],pad=n=>n<10?'0'+n:n;
function svW(){
  let s=iS.value.trim(),p=iP.value;
  if(!s||p.length<8)return alert('Tên Wi-Fi trống hoặc mật khẩu < 8 ký tự!');
  if(confirm('Đổi Wi-Fi thành "'+s+'" và khởi động lại?'))fetch('/wifi?ssid='+encodeURIComponent(s)+'&pass='+encodeURIComponent(p)).then(r=>r.text()).then(t=>{wM.classList.remove('show');alert(t);});
}
function draw(rta,geq){
  const ctx=cv.getContext('2d'),w=cv.width,h=cv.height;ctx.clearRect(0,0,w,h);ctx.strokeStyle='#1f242c';
  for(let i=1;i<4;i++){ctx.beginPath();ctx.moveTo(0,h*i/4);ctx.lineTo(w,h*i/4);ctx.stroke();}
  if(rta&&rta.length===100){
    ctx.beginPath();ctx.moveTo(0,h);for(let i=0;i<100;i++)ctx.lineTo(i*w/99,h-(rta[i]/100)*(h-14));
    ctx.lineTo(w,h);ctx.fillStyle='#00d2ff33';ctx.fill();ctx.strokeStyle='#00d2ff';ctx.lineWidth=1.6;ctx.stroke();
  }
  if(geq&&geq.length===31){
    ctx.beginPath();for(let i=0;i<31;i++){let x=i*w/30,y=(h*.22)+((.5-geq[i]/100)*2)*(h*.68);i?ctx.lineTo(x,y):ctx.moveTo(x,y);}
    ctx.strokeStyle='#f1c40f';ctx.lineWidth=2;ctx.stroke();
  }
}
function ui(d){
  if(d.ssid!==undefined){cs=d.ssid;cp=d.pass||'';wS.textContent=cs;wC.textContent=(d.sta||0)+' thiết bị';}
  for(let i=1;i<=4;i++)document.getElementById('m'+i).classList.toggle('act',i===d.mics);
  for(let i=0;i<=2;i++)document.getElementById('s'+i).classList.toggle('act',i===d.sens);
  for(let i=0;i<=3;i++)document.getElementById('c'+i).classList.toggle('act',i===d.cut);
  byp=d.byp;bB.classList.toggle('on',byp);bB.textContent=byp?'BYPASS: ĐANG TẠM NGẮT GEQ':'CHỐNG HÚ: ĐANG BẬT (ACTIVE)';
  mCh=d.fx4?16:32;chs=d.chs||[1,2,3,4];
  if(lM!==d.mics||lF!==d.fx4||lC!==mCh||JSON.stringify(chs)!==window._p){
    cG.style.gridTemplateColumns='repeat('+d.mics+',1fr)';let h='';
    for(let i=0;i<d.mics;i++){h+='<div class="cs"><span>Mic '+(i+1)+' ('+(d.fx4?fx4[i]:fx8[i])+')</span><select onchange="fetch('/set?idx='+i+'&ch='+this.value).then(r=>r.json()).then(ui)">';for(let c=1;c<=mCh;c++)h+='<option value="'+c+'"'+(chs[i]===c?' selected':'')+'>CH '+pad(c)+'</option>';h+='</select></div>';}
    cG.innerHTML=h;lM=d.mics;lF=d.fx4;lC=mCh;window._p=JSON.stringify(chs);
  }
  desc.innerHTML='<b>Quét:</b> CH '+chs.slice(0,d.mics).map(pad).join(', ')+' • 20Hz–20kHz'+(d.fx4?' • Giữ FX1/FX2':'');
  dL.className='dot'+(d.eth?' ok':'');dM.className='dot'+(d.m32?' ok':'');mB.className='box row mb'+(d.m32?'':' off');
  mN.textContent=d.m32?d.model:(d.eth?'Đang dò Mixer...':'Mất LAN');mF.textContent=(d.m32&&d.fw)?('FW '+d.fw):'';
  if(d.rch)rCh.textContent='CH '+pad(d.rch);
  if(d.cpu!==undefined){let cl=d.cpu>75?'#e74c3c':(d.cpu>45?'#f1c40f':'#2ecc71');cB.style.width=Math.min(100,d.cpu)+'%';cB.style.background=cl;cV.textContent=d.cpu.toFixed(1)+'%';cV.style.color=cl;}
  draw(d.rta,d.geq);
}
const sc=(k,v)=>fetch('/set?'+k+'='+v).then(r=>r.json()).then(ui);
function tCfg(){
  tc++;clearTimeout(tt);
  if(tc<5){bC.classList.add('warn');bC.textContent='Bấm thêm '+(5-tc)+' lần để cấu hình...';tt=setTimeout(()=>{tc=0;bC.classList.remove('warn');bC.textContent='Cấu hình tự động Mixer (FX & Insert)';},3000);}
  else{tc=0;bC.classList.remove('warn');fetch('/cfgmixer').then(r=>alert(r.ok?'Đã cấu hình FX, Insert & RTA!':'Chưa kết nối Mixer!'));}
}
const ld=()=>fetch('/status').then(r=>r.json()).then(ui).catch(()=>{});ld();setInterval(ld,200);
</script></body></html>
)=====";

inline void txLan(const uint8_t* d, size_t l, uint16_t p = 0) {
  if (ethOk) { UdpRTA.beginPacket(m32Ip, p ? p : activeMixerPort); UdpRTA.write(d, l); UdpRTA.endPacket(); }
}

inline void setGeq(uint8_t s, uint8_t b, float g) {
  uint8_t n = (s & 1) ? (b + 32) : b;
  pktGeq[4] = '0' + ((is4FxMode ? 3 : 5) + (s > 1));
  pktGeq[10] = '0' + n / 10; pktGeq[11] = '0' + n % 10;
  uint32_t raw; memcpy(&raw, &g, 4); raw = __builtin_bswap32(raw); memcpy(pktGeq + 20, &raw, 4);
  txLan(pktGeq, 24);
}

void resetGEQ(uint8_t startSlot = 0) {
  gpio_set_level(LED_PIN, 1);
  for (uint8_t i = startSlot; i < 4; i++) {
    hasSig[i] = false;
    for (uint8_t b = 0; b < 31; b++) {
      geqGain[i][b] = 0.50f; tCut[i][b] = 0; holdDly[i][b] = 4000; wasRel[i][b] = false;
      setGeq(i, b + 1, 0.50f); vTaskDelay(pdMS_TO_TICKS(1));
    }
  }
  isLock = false; gpio_set_level(LED_PIN, 0);
}

void syncAllToM32() {
  if (!ethOk) return;
  if (curIdx >= activeMics) curIdx = 0;
  resetGEQ(activeMics);
  txLan(pktInfo, 8);
  pktSrc[27] = lastRtaCh = micCh[curIdx]; txLan(pktSrc, 28); txLan(pktMtr, 24);
  for (uint8_t i = 0; i < activeMics; i++) {
    pktMut[4] = '0' + micCh[i] / 10; pktMut[5] = '0' + micCh[i] % 10; txLan(pktMut, 16);
    for (uint8_t b = 0; b < 31; b++) { setGeq(i, b + 1, geqGain[i][b]); delayMicroseconds(500); }
  }
  tRenew = tMute = tSw = millis(); isSw = true; needFullSync = false;
}

void IRAM_ATTR bridgeTask(void* p) {
  uint32_t busy = 0, last = millis();
  auto brg = [](WiFiUDP& uW, WiFiUDP& uL, uint16_t pt, IPAddress& ip, uint16_t& pPt, bool& ok) {
    int l;
    while ((l = uW.parsePacket()) > 0) {
      if (!ok || uW.remoteIP() != ip || uW.remotePort() != pPt) { ip = uW.remoteIP(); pPt = uW.remotePort(); ok = true; }
      if ((l = uW.read(brgBuf, sizeof(brgBuf))) > 0 && ethOk) { uL.beginPacket(m32Ip, pt); uL.write(brgBuf, l); uL.endPacket(); }
    }
    if (ok && ethOk) while ((l = uL.parsePacket()) > 0) if ((l = uL.read(brgBuf, sizeof(brgBuf))) > 0) { uW.beginPacket(ip, pPt); uW.write(brgBuf, l); uW.endPacket(); }
  };
  for (;;) {
    uint32_t s = esp_cpu_get_cycle_count();
    server.handleClient();
    brg(UdpBrgWifiM32, UdpBrgLanM32, 10023, pcIpM32, pcPortM32, hasPcM32);
    brg(UdpBrgWifiXAir, UdpBrgLanXAir, 10024, pcIpXAir, pcPortXAir, hasPcXAir);
    busy += (esp_cpu_get_cycle_count() - s);
    uint32_t now = millis();
    if (now - last >= 500) { c0Load = min(100.0f, (busy / ((now - last) * 2400.0f)) + 2.0f); busy = 0; last = now; }
    vTaskDelay(1);
  }
}

void IRAM_ATTR antiFeedbackTask(void* p) {
  uint32_t busy = 0, lastCalc = millis();
  for (;;) {
    uint32_t startCyc = esp_cpu_get_cycle_count(), now = millis();
    if (reqReset) { reqReset = false; resetGEQ(); }
    if (reqCfgMixer && ethOk && m32Alive) {
      reqCfgMixer = false; gpio_set_level(LED_PIN, 1); txLan(pktRtaPos, 24); vTaskDelay(pdMS_TO_TICKS(5));
      uint8_t baseIns = is4FxMode ? 5 : 9, maxCh = is4FxMode ? 16 : 32;
      for (uint8_t k = 0; k < (activeMics > 2 ? 2 : 1); k++) {
        char fx = (is4FxMode ? '3' : '5') + k; pktFxType[4] = fx; txLan(pktFxType, 20);
        if (is4FxMode) { pktFxIns[4] = fx; txLan(pktFxIns, 20); }
        vTaskDelay(pdMS_TO_TICKS(10));
      }
      for (uint8_t ch = 1; ch <= maxCh; ch++) {
        bool sel = false; for (uint8_t i = 0; i < activeMics; i++) if (micCh[i] == ch) sel = true;
        if (!sel) { pktInsOn[4] = '0' + ch / 10; pktInsOn[5] = '0' + ch % 10; pktInsOn[23] = 0; txLan(pktInsOn, 24); vTaskDelay(pdMS_TO_TICKS(2)); }
      }
      for (uint8_t i = 0; i < activeMics; i++) {
        uint8_t ch = micCh[i]; if (ch < 1 || ch > maxCh) continue;
        pktInsSel[4] = pktInsPos[4] = pktInsOn[4] = '0' + ch / 10;
        pktInsSel[5] = pktInsPos[5] = pktInsOn[5] = '0' + ch % 10;
        pktInsSel[27] = baseIns + i; pktInsPos[27] = 1; pktInsOn[23] = !isBypass;
        txLan(pktInsSel, 28); txLan(pktInsPos, 28); txLan(pktInsOn, 24); vTaskDelay(pdMS_TO_TICKS(3));
      }
      gpio_set_level(LED_PIN, 0);
    }

    if (gpio_get_level(RESET_PIN) == 0) {
      vTaskDelay(pdMS_TO_TICKS(25));
      if (gpio_get_level(RESET_PIN) == 0) {
        uint32_t t0 = millis(); resetGEQ();
        while (gpio_get_level(RESET_PIN) == 0) {
          if (millis() - t0 >= 8000) {
            prefs.putString("ap_ssid", DEF_SSID); prefs.putString("ap_pass", DEF_PASS);
            for (int k = 0; k < 6; k++) { gpio_set_level(LED_PIN, k & 1); vTaskDelay(pdMS_TO_TICKS(100)); }
            ESP.restart();
          }
          vTaskDelay(pdMS_TO_TICKS(10));
        }
      }
    }

    if ((!ethOk || !m32Alive) && now - tBlink > 250) { tBlink = now; static uint8_t st = 0; gpio_set_level(LED_PIN, st ^= 1); }

    if (ethOk) {
      if (now - tPing > 600) { tPing = now; if (!m32Alive) { txLan(pktInfo, 8, 10023); txLan(pktInfo, 8, 10024); } else txLan(pktInfo, 8); }
      if (m32Alive && (now - tLastRx > 1200)) { m32Alive = isLock = false; needFullSync = true; strcpy(mixerModel, "Mất kết nối Mixer"); mixerFw[0] = 0; }

      uint8_t limit = activeMics; float curSens = SENS[sensLevel], curMin = MAX_CUT[maxCutLevel];
      int sz;
      while ((sz = UdpRTA.parsePacket()) > 0) {
        tLastRx = now;
        if (!m32Alive) { activeMixerPort = (UdpRTA.remotePort() == 10024) ? 10024 : 10023; is4FxMode = (activeMixerPort == 10024); m32Alive = needFullSync = true; gpio_set_level(LED_PIN, 0); }
        if (sz == 424) {
          UdpRTA.read(rtaBuf, 424);
          if (!memcmp(rtaBuf, "/meters/4", 9)) {
            const float* rta = (const float*)(rtaBuf + 24); float maxV = 0, sumV = 0; uint8_t maxI = 0;
            for (uint8_t i = 0; i < 100; i++) {
              float v = rta[i]; sumV += v; if (v > maxV) { maxV = v; maxI = i; }
              webRta[i] = constrain((int)(v * 115.0f), 0, 100);
            }
            if (isBypass) gpio_set_level(LED_PIN, 0);
            else if (isSw) { if (now - tSw > 50) isSw = false; }
            else if (curIdx < limit) {
              float avgV = sumV * 0.01f; hasSig[curIdx] = (maxV > 0.12f);
              if (maxV > 0.35f && maxV > avgV * curSens) {
                if (!isLock) { isLock = true; tLock = now; }
                uint8_t band = RTA_BAND[maxI], bIdx = band - 1; uint32_t dt = now - tCut[curIdx][bIdx];
                if (wasRel[curIdx][bIdx] || (tCut[curIdx][bIdx] && dt < 12000 && dt > 1500)) holdDly[curIdx][bIdx] = 20000;
                if (geqGain[curIdx][bIdx] > curMin) {
                  geqGain[curIdx][bIdx] = max(curMin, geqGain[curIdx][bIdx] - ((maxV > avgV * (curSens + 1.7f)) ? 0.06f : 0.025f));
                  tCut[curIdx][bIdx] = now; wasRel[curIdx][bIdx] = false; setGeq(curIdx, band, geqGain[curIdx][bIdx]); gpio_set_level(LED_PIN, 1);
                }
              } else { if (isLock) { isLock = false; tSw = now; } gpio_set_level(LED_PIN, 0); }
            }
          }
        } else if (sz == 24) {
          UdpRTA.read(rtaBuf, 24);
          if (!memcmp(rtaBuf, "/ch/", 4) && !memcmp(rtaBuf + 6, "/mix/on", 7)) {
            uint8_t ch = (rtaBuf[4] - '0') * 10 + (rtaBuf[5] - '0');
            if (ch >= 1 && ch <= 32) isMuted[ch - 1] = (rtaBuf[23] == 0);
          }
        } else if (sz > 16 && sz < 120) {
          int r = UdpRTA.read(rtaBuf, sizeof(rtaBuf) - 1); rtaBuf[r] = 0;
          if (!memcmp(rtaBuf, "/info", 5)) {
            int idx = 16, f = 0; const char* fd[4] = {0};
            while (idx < r && f < 4) { if (rtaBuf[idx]) { fd[f++] = (const char*)(rtaBuf + idx); while (idx < r && rtaBuf[idx]) idx++; } idx++; }
            if (fd[2] && *fd[2]) { snprintf(mixerModel, sizeof(mixerModel), "%s", fd[2]); is4FxMode = (activeMixerPort == 10024 || !strncmp(fd[2], "MR", 2) || !strncmp(fd[2], "XR", 2) || !strcmp(fd[2], "X18")); }
            if (fd[3] && *fd[3]) snprintf(mixerFw, sizeof(mixerFw), "%s", fd[3]);
          }
        } else UdpRTA.flush();
      }

      if (m32Alive && needFullSync) syncAllToM32();
      if (m32Alive) {
        if (now - tBgSync > 16) {
          tBgSync = now; if (bgIdx >= limit) bgIdx = 0; setGeq(bgIdx, bgBand + 1, geqGain[bgIdx][bgBand]);
          if (++bgBand >= 31) { bgBand = 0; bgIdx = (bgIdx + 1) % limit; }
        }
        if (now - tRenew > 7000) { txLan(pktMtr, 24); tRenew = now; }
        if (now - tMute > 1500) { for (uint8_t i = 0; i < limit; i++) { pktMut[4] = '0' + micCh[i] / 10; pktMut[5] = '0' + micCh[i] % 10; txLan(pktMut, 16); } tMute = now; }
        if (!isBypass) {
          if (curIdx >= limit) curIdx = 0;
          uint32_t swT = (limit == 1) ? 500 : (isMuted[micCh[curIdx] - 1] ? 15 : (hasSig[curIdx] ? 240 : 75));
          if (isLock ? (now - tLock >= 1200) : (now - tSw > swT)) {
            isLock = false;
            if (limit > 1) for (uint8_t s = 0; s < limit; s++) { curIdx = (curIdx + 1) % limit; if (!isMuted[micCh[curIdx] - 1]) break; }
            if (lastRtaCh != micCh[curIdx] || limit > 1) { pktSrc[27] = lastRtaCh = micCh[curIdx]; txLan(pktSrc, 28); isSw = true; }
            tSw = now;
          }
          if (now - tRel > 500) {
            tRel = now;
            for (uint8_t i = 0; i < limit; i++) for (uint8_t b = 0; b < 31; b++)
              if (geqGain[i][b] < 0.495f && (now - tCut[i][b] > holdDly[i][b])) {
                wasRel[i][b] = true; geqGain[i][b] += 0.02f;
                if (geqGain[i][b] >= 0.50f) { geqGain[i][b] = 0.50f; wasRel[i][b] = false; holdDly[i][b] = 4000; }
                setGeq(i, b + 1, geqGain[i][b]);
              }
          }
        }
      }
    }
    busy += (esp_cpu_get_cycle_count() - startCyc);
    uint32_t nowEnd = millis();
    if (nowEnd - lastCalc >= 500) { c1Load = min(100.0f, (busy / ((nowEnd - lastCalc) * 2400.0f)) + 0.5f); busy = 0; lastCalc = nowEnd; }
    vTaskDelay(1);
  }
}

void sendJson() {
  char rtaS[420], geqS[140], buf[1200]; int rp = 0, gp = 0;
  for (int i = 0; i < 100; i++) rp += snprintf(rtaS + rp, sizeof(rtaS) - rp, "%u%s", webRta[i], i < 99 ? "," : "");
  uint8_t v = (curIdx < activeMics) ? curIdx : 0;
  for (int b = 0; b < 31; b++) gp += snprintf(geqS + gp, sizeof(geqS) - gp, "%u%s", (uint8_t)(geqGain[v][b] * 100.0f), b < 30 ? "," : "");
  String sEsc = apSsid, pEsc = apPass; sEsc.replace("\\", "\\\\"); sEsc.replace("\"", "\\\""); pEsc.replace("\\", "\\\\"); pEsc.replace("\"", "\\\"");
  snprintf(buf, sizeof(buf),
    "{\"ssid\":\"%s\",\"pass\":\"%s\",\"sta\":%u,\"mics\":%u,\"sens\":%u,\"cut\":%u,\"byp\":%s,\"eth\":%s,\"m32\":%s,\"fx4\":%s,\"model\":\"%s\",\"fw\":\"%s\",\"cpu\":%.1f,\"rch\":%u,\"chs\":[%u,%u,%u,%u],\"rta\":[%s],\"geq\":[%s]}",
    sEsc.c_str(), pEsc.c_str(), WiFi.softAPgetStationNum(), activeMics, sensLevel, maxCutLevel,
    isBypass ? "true" : "false", ethOk ? "true" : "false", m32Alive ? "true" : "false", is4FxMode ? "true" : "false",
    mixerModel, mixerFw, max(c0Load, c1Load), lastRtaCh, micCh[0], micCh[1], micCh[2], micCh[3], rtaS, geqS);
  server.send(200, "application/json", buf);
}

void setup() {
  setCpuFrequencyMhz(240);
  gpio_set_direction(RESET_PIN, GPIO_MODE_INPUT); gpio_set_pull_mode(RESET_PIN, GPIO_PULLUP_ONLY); gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

  prefs.begin("afb_cfg", false);
  apSsid = prefs.getString("ap_ssid", DEF_SSID); apPass = prefs.getString("ap_pass", DEF_PASS);
  if (!apSsid.length() || apSsid.length() > 31) apSsid = DEF_SSID;
  if (apPass.length() < 8 || apPass.length() > 63) apPass = DEF_PASS;
  activeMics = constrain(prefs.getUChar("mics", 4), 1, 4);
  sensLevel = min((uint8_t)2, prefs.getUChar("sens", 1));
  maxCutLevel = min((uint8_t)3, prefs.getUChar("cut", 2));
  for (uint8_t i = 0; i < 4; i++) {
    char k[8]; snprintf(k, sizeof(k), "ch%u", i); micCh[i] = constrain(prefs.getUChar(k, i + 1), 1, 32);
    for (uint8_t b = 0; b < 31; b++) { geqGain[i][b] = 0.50f; holdDly[i][b] = 4000; }
  }

  WiFi.onEvent([](WiFiEvent_t e) {
    if (e == ARDUINO_EVENT_ETH_GOT_IP) ethOk = needFullSync = true;
    else if (e == ARDUINO_EVENT_ETH_DISCONNECTED || e == ARDUINO_EVENT_ETH_STOP) { ethOk = m32Alive = false; needFullSync = true; strcpy(mixerModel, "Mất kết nối LAN"); mixerFw[0] = 0; }
  });
  ETH.begin();
  ETH.config(localLanIp, gateway, subnet);
  WiFi.mode(WIFI_AP); WiFi.softAP(apSsid.c_str(), apPass.c_str()); WiFi.setSleep(false);

  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", INDEX_HTML); });
  server.on("/status", HTTP_GET, sendJson);
  server.on("/reset", HTTP_GET, []() { reqReset = true; server.send(200, "text/plain", "OK"); });
  server.on("/cfgmixer", HTTP_GET, []() { if (!ethOk || !m32Alive) server.send(503, "text/plain", "OFF"); else { reqCfgMixer = true; server.send(200, "text/plain", "OK"); } });
  server.on("/wifi", HTTP_GET, []() {
    String s = server.arg("ssid"), p = server.arg("pass"); s.trim();
    if (!s.length() || s.length() > 31 || p.length() < 8 || p.length() > 63) { server.send(400, "text/plain", "SSID/Pass khong hop le!"); return; }
    prefs.putString("ap_ssid", s); prefs.putString("ap_pass", p);
    server.send(200, "text/plain", "Da luu Wi-Fi! Dang khoi dong lai..."); delay(600); ESP.restart();
  });
  server.on("/set", HTTP_GET, []() {
    if (server.hasArg("mics")) { int m = server.arg("mics").toInt(); if (m >= 1 && m <= 4 && m != activeMics) { activeMics = m; prefs.putUChar("mics", m); curIdx = bgIdx = bgBand = 0; needFullSync = true; } }
    if (server.hasArg("idx") && server.hasArg("ch")) {
      int idx = server.arg("idx").toInt(), ch = server.arg("ch").toInt();
      if (idx >= 0 && idx < 4 && ch >= 1 && ch <= (is4FxMode ? 16 : 32) && micCh[idx] != ch) { micCh[idx] = ch; char k[8]; snprintf(k, sizeof(k), "ch%d", idx); prefs.putUChar(k, ch); needFullSync = true; }
    }
    if (server.hasArg("sens")) { int s = server.arg("sens").toInt(); if (s >= 0 && s <= 2 && s != sensLevel) { sensLevel = s; prefs.putUChar("sens", s); } }
    if (server.hasArg("cut")) {
      int c = server.arg("cut").toInt();
      if (c >= 0 && c <= 3 && c != maxCutLevel) {
        maxCutLevel = c; prefs.putUChar("cut", c); float nM = MAX_CUT[c];
        for (uint8_t i = 0; i < 4; i++) for (uint8_t b = 0; b < 31; b++) if (geqGain[i][b] < nM) { geqGain[i][b] = nM; setGeq(i, b + 1, nM); }
      }
    }
    if (server.hasArg("byp")) {
      bool b = server.arg("byp").toInt() == 1;
      if (b != isBypass) {
        isBypass = b; isLock = false;
        if (ethOk && m32Alive) for (uint8_t i = 0; i < activeMics; i++) {
          uint8_t ch = micCh[i]; if (ch >= 1 && ch <= (is4FxMode ? 16 : 32)) { pktInsOn[4] = '0' + ch / 10; pktInsOn[5] = '0' + ch % 10; pktInsOn[23] = !isBypass; txLan(pktInsOn, 24); vTaskDelay(pdMS_TO_TICKS(2)); }
        }
      }
    }
    sendJson();
  });
  server.on("/update", HTTP_GET, []() {
    if (!server.authenticate("admin", DEF_PASS)) return server.requestAuthentication();
    server.send(200, "text/html", "<form method='POST' action='/update' enctype='multipart/form-data'><input type='file' name='update'><input type='submit' value='NAP'></form>");
  });
  server.on("/update", HTTP_POST, []() {
    if (!server.authenticate("admin", DEF_PASS)) return server.requestAuthentication();
    server.send(200, "text/plain", Update.hasError() ? "LOI!" : "OK!"); delay(300); ESP.restart();
  }, []() {
    if (!server.authenticate("admin", DEF_PASS)) return;
    HTTPUpload& u = server.upload();
    if (u.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
    else if (u.status == UPLOAD_FILE_WRITE) Update.write(u.buf, u.currentSize);
    else if (u.status == UPLOAD_FILE_END) Update.end(true);
  });
  server.begin();

  UdpRTA.begin(8888);
  UdpBrgWifiM32.begin(10023); UdpBrgLanM32.begin(10025);
  UdpBrgWifiXAir.begin(10024); UdpBrgLanXAir.begin(10026);

  xTaskCreatePinnedToCore(bridgeTask, "Brg", 4096, NULL, 2, NULL, 0);
  xTaskCreatePinnedToCore(antiFeedbackTask, "AFB", 8192, NULL, 4, NULL, 1);
  uint32_t t0 = millis(); while (!ethOk && millis() - t0 < 3000) delay(50);
  if (ethOk) { txLan(pktInfo, 8, 10023); txLan(pktInfo, 8, 10024); }
}

void loop() { vTaskDelete(NULL); }
