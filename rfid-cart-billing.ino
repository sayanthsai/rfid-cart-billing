#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <MFRC522v2.h>
#include <MFRC522DriverSPI.h>
#include <MFRC522DriverPinSimple.h>

// ---------------- OLED ----------------
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE, 27, 26);

// ---------------- RFID ----------------
MFRC522DriverPinSimple ss_pin(5);
MFRC522DriverSPI driver{ss_pin};
MFRC522 mfrc522{driver};

// ---------------- WIFI AP ----------------
const char* ssid     = "SmartCart";
const char* password = "CHANGE_ME_1234";
AsyncWebServer server(80);

// ---------------- CART DATA ----------------
int    totalPrice  = 0;
int    totalItems  = 0;
String lastItem    = "-";
int    lastPrice   = 0;
unsigned long lastScanTime = 0;

// ============================================================
//  OLED DISPLAY  –  128 x 64 px
//
//  Layout:
//  ┌──────────────────────────────┐  y  0
//  │  SMARTCART          3 ITEMS  │     ← inverted header
//  ├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┤  y 14
//  │  LAST ITEM                   │
//  │  Apple                  Rs30 │     ← bold item name + price
//  ├╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌┤  y 38
//  │  TOTAL                       │
//  │  Rs210           +Rs30 added │     ← large total + status
//  └──────────────────────────────┘  y 63
// ============================================================
void updateOLED() {
  u8g2.clearBuffer();

  // ── Zone 1: Inverted header bar ──────────────────────────
  u8g2.setDrawColor(1);
  u8g2.drawBox(0, 0, 128, 14);

  u8g2.setDrawColor(0);                       // black ink on white box

  u8g2.setFont(u8g2_font_7x13B_tr);           // bold 7×13
  u8g2.drawStr(3, 11, "SmartCart");

  // Item count – right-aligned in header
  u8g2.setFont(u8g2_font_5x7_tr);
  String cntStr = String(totalItems) + " item" + (totalItems != 1 ? "s" : "");
  u8g2.drawStr(127 - u8g2.getStrWidth(cntStr.c_str()) - 2, 10, cntStr.c_str());

  u8g2.setDrawColor(1);                       // back to white ink

  // ── Zone 2: Last scanned item ─────────────────────────────
  u8g2.setFont(u8g2_font_5x7_tr);
  u8g2.drawStr(0, 23, "LAST ITEM");

  // Item name – bold, truncated to 12 chars
  u8g2.setFont(u8g2_font_8x13B_tr);
  String dItem = lastItem.length() > 12 ? lastItem.substring(0, 12) : lastItem;
  u8g2.drawStr(0, 35, dItem.c_str());

  // Price – right-aligned on same baseline
  u8g2.setFont(u8g2_font_6x10_tr);
  String pStr = (lastPrice > 0) ? ("Rs" + String(lastPrice)) : "---";
  u8g2.drawStr(127 - u8g2.getStrWidth(pStr.c_str()), 35, pStr.c_str());

  // ── Dashed divider ────────────────────────────────────────
  for (int x = 0; x < 128; x += 4) {
    u8g2.drawPixel(x,     38);
    u8g2.drawPixel(x + 1, 38);
  }

  // ── Zone 3: Total amount ──────────────────────────────────
  u8g2.setFont(u8g2_font_5x7_tr);
  u8g2.drawStr(0, 47, "TOTAL");

  // Large total value
  u8g2.setFont(u8g2_font_10x20_tr);
  String tStr = "Rs" + String(totalPrice);
  u8g2.drawStr(0, 63, tStr.c_str());

  // Right side: status hint
  u8g2.setFont(u8g2_font_5x7_tr);
  if (totalItems == 0) {
    // Blinking prompt – alternate every ~500 ms using millis
    if ((millis() / 500) % 2 == 0) {
      u8g2.drawStr(80, 63, "SCAN ->");
    }
  } else if (lastPrice > 0) {
    String addedStr = "+" + String(lastPrice);
    u8g2.drawStr(127 - u8g2.getStrWidth(addedStr.c_str()), 63, addedStr.c_str());
  }

  u8g2.sendBuffer();
}

// ============================================================
//  HTML UI
// ============================================================
String getHTML() {
  String html = R"rawhtml(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SmartCart</title>
<link href="https://fonts.googleapis.com/css2?family=Syne:wght@400;700;800&family=DM+Mono:wght@400;500&display=swap" rel="stylesheet">
<style>
  :root{
    --bg:#0a0a0f;--surface:#12121a;--card:#1a1a27;--border:#2a2a3d;
    --accent:#00ff88;--accent2:#7c6aff;--danger:#ff4d6d;
    --text:#e8e8f0;--muted:#6b6b8a;--radius:16px;
  }
  *{box-sizing:border-box;margin:0;padding:0}
  body{
    background:var(--bg);color:var(--text);font-family:'DM Mono',monospace;
    min-height:100vh;display:flex;flex-direction:column;align-items:center;
    padding:24px 16px 40px;position:relative;overflow-x:hidden;
  }
  body::before{
    content:'';position:fixed;inset:0;
    background-image:linear-gradient(rgba(0,255,136,.04) 1px,transparent 1px),
      linear-gradient(90deg,rgba(0,255,136,.04) 1px,transparent 1px);
    background-size:40px 40px;pointer-events:none;z-index:0;
  }
  .wrap{position:relative;z-index:1;width:100%;max-width:420px}
  header{display:flex;align-items:center;gap:12px;margin-bottom:28px;padding:0 4px}
  .logo{
    width:44px;height:44px;border-radius:12px;
    background:linear-gradient(135deg,var(--accent2),var(--accent));
    display:flex;align-items:center;justify-content:center;font-size:22px;flex-shrink:0;
    box-shadow:0 0 24px rgba(0,255,136,.25);
  }
  header h1{font-family:'Syne',sans-serif;font-size:22px;font-weight:800;letter-spacing:-.5px}
  header h1 span{color:var(--accent)}
  .dot{
    width:8px;height:8px;border-radius:50%;background:var(--accent);
    box-shadow:0 0 8px var(--accent);animation:pulse 2s ease-in-out infinite;margin-left:auto;
  }
  @keyframes pulse{0%,100%{opacity:1;transform:scale(1)}50%{opacity:.5;transform:scale(.7)}}
  .scan-card{
    background:var(--card);border:1px solid var(--border);border-radius:var(--radius);
    padding:20px 22px;margin-bottom:16px;position:relative;overflow:hidden;
    transition:border-color .3s,box-shadow .3s;
  }
  .scan-card::after{
    content:'';position:absolute;top:0;left:0;right:0;height:2px;
    background:linear-gradient(90deg,transparent,var(--accent),transparent);
    animation:scanline 3s linear infinite;
  }
  @keyframes scanline{0%{transform:translateX(-100%)}100%{transform:translateX(100%)}}
  .scan-label{font-size:10px;letter-spacing:2px;text-transform:uppercase;color:var(--muted);margin-bottom:10px}
  .scan-item{font-family:'Syne',sans-serif;font-size:26px;font-weight:800;color:var(--text);line-height:1;margin-bottom:6px}
  .scan-price{font-size:15px;color:var(--accent);font-weight:500;display:flex;align-items:center;gap:6px}
  .scan-price .badge{
    background:rgba(0,255,136,.12);border:1px solid rgba(0,255,136,.25);
    border-radius:6px;padding:2px 8px;font-size:12px;
  }
  .stats{display:grid;grid-template-columns:1fr 1fr;gap:14px;margin-bottom:16px}
  .stat{
    background:var(--card);border:1px solid var(--border);border-radius:var(--radius);
    padding:18px 16px;display:flex;flex-direction:column;gap:6px;
  }
  .stat-label{font-size:10px;letter-spacing:2px;text-transform:uppercase;color:var(--muted)}
  .stat-value{font-family:'Syne',sans-serif;font-size:28px;font-weight:700;color:var(--text);line-height:1}
  .stat-value.green{color:var(--accent);font-size:14px;padding-top:4px}
  .items-wrap{
    background:var(--card);border:1px solid var(--border);border-radius:var(--radius);
    padding:20px 22px;margin-bottom:16px;
  }
  .items-header{font-size:10px;letter-spacing:2px;text-transform:uppercase;color:var(--muted);margin-bottom:14px}
  #item-list{list-style:none;display:flex;flex-direction:column;gap:8px;min-height:28px}
  #item-list li{
    display:flex;justify-content:space-between;align-items:center;
    padding:10px 12px;background:var(--surface);border-radius:10px;
    font-size:14px;animation:slideIn .3s ease;
  }
  @keyframes slideIn{from{opacity:0;transform:translateY(-6px)}to{opacity:1;transform:translateY(0)}}
  .iname{color:var(--text)}.iprice{color:var(--accent);font-weight:500}
  .empty-msg{color:var(--muted);font-size:13px;text-align:center;padding:8px 0}
  .total-bar{
    background:linear-gradient(135deg,#1a1a2e,#16213e);border:1px solid var(--border);
    border-radius:var(--radius);padding:20px 22px;
    display:flex;justify-content:space-between;align-items:center;margin-bottom:20px;
  }
  .total-label{font-size:11px;letter-spacing:2px;text-transform:uppercase;color:var(--muted)}
  .total-amount{
    font-family:'Syne',sans-serif;font-size:36px;font-weight:800;
    color:var(--accent);letter-spacing:-1px;text-shadow:0 0 30px rgba(0,255,136,.35);
  }
  #pay-btn{
    width:100%;padding:18px;border:none;border-radius:var(--radius);
    background:linear-gradient(135deg,#1a73e8,#1557b0);color:#fff;
    font-family:'Syne',sans-serif;font-size:17px;font-weight:700;letter-spacing:.3px;
    cursor:pointer;display:flex;align-items:center;justify-content:center;gap:10px;
    transition:transform .15s,box-shadow .15s,opacity .15s;
    box-shadow:0 8px 30px rgba(26,115,232,.4);position:relative;overflow:hidden;margin-bottom:12px;
  }
  #pay-btn::before{content:'';position:absolute;inset:0;background:linear-gradient(135deg,rgba(255,255,255,.12),transparent);pointer-events:none}
  #pay-btn:hover:not(:disabled){transform:translateY(-2px);box-shadow:0 12px 40px rgba(26,115,232,.55)}
  #pay-btn:active:not(:disabled){transform:translateY(0);opacity:.9}
  #pay-btn:disabled{opacity:.45;cursor:not-allowed}
  .gpay-g{font-size:20px;font-weight:900;font-style:italic}
  #clear-btn{
    width:100%;padding:13px;border:1px solid var(--border);border-radius:var(--radius);
    background:transparent;color:var(--muted);font-family:'Syne',sans-serif;
    font-size:14px;font-weight:600;cursor:pointer;
    transition:border-color .2s,color .2s,background .2s;
  }
  #clear-btn:hover:not(:disabled){border-color:var(--danger);color:var(--danger);background:rgba(255,77,109,.06)}
  #clear-btn:disabled{opacity:.3;cursor:not-allowed}
  #toast{
    position:fixed;bottom:30px;left:50%;transform:translateX(-50%) translateY(80px);
    background:var(--accent);color:#000;font-family:'Syne',sans-serif;font-weight:700;font-size:14px;
    padding:12px 24px;border-radius:40px;
    transition:transform .4s cubic-bezier(.175,.885,.32,1.275);z-index:99;white-space:nowrap;
  }
  #toast.show{transform:translateX(-50%) translateY(0)}
  footer{margin-top:32px;font-size:11px;color:var(--muted);letter-spacing:1px;text-align:center}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div class="logo">&#128722;</div>
    <h1>Smart<span>Cart</span></h1>
    <div class="dot"></div>
  </header>

  <div class="scan-card" id="scan-card">
    <div class="scan-label">Last Scanned</div>
    <div class="scan-item" id="last-item">)rawhtml";
  html += lastItem;
  html += R"rawhtml(</div>
    <div class="scan-price">
      <span id="last-price">&#8377;)rawhtml";
  html += String(lastPrice);
  html += R"rawhtml(</span>
      <span class="badge" id="last-badge">)rawhtml";
  html += (lastPrice > 0 ? "ADDED" : "NONE");
  html += R"rawhtml(</span>
    </div>
  </div>

  <div class="stats">
    <div class="stat">
      <span class="stat-label">Items</span>
      <span class="stat-value" id="total-items">)rawhtml";
  html += String(totalItems);
  html += R"rawhtml(</span>
    </div>
    <div class="stat">
      <span class="stat-label">Status</span>
      <span class="stat-value green">LIVE &#9679;</span>
    </div>
  </div>

  <div class="items-wrap">
    <div class="items-header">Cart Items</div>
    <ul id="item-list">
      <li class="empty-msg" id="empty-msg">Scan items to add them &#8594;</li>
    </ul>
  </div>

  <div class="total-bar">
    <div class="total-label">Grand Total</div>
    <div class="total-amount" id="grand-total">&#8377;)rawhtml";
  html += String(totalPrice);
  html += R"rawhtml(</div>
  </div>

  <button id="pay-btn" disabled>
    <span class="gpay-g">G</span>&nbsp;Pay &#8377;<span id="pay-amount">0</span>&nbsp;with Google Pay
  </button>
  <button id="clear-btn" disabled>&#128465; Clear Cart</button>
</div>

<div id="toast">&#10003; Cart reset!</div>
<footer>SmartCart Terminal &middot; ESP32</footer>

<script>
let cartItems=[],prevItems=0,prevTotal=0,prevLast="-",prevPrice=0;

function renderList(){
  const ul=document.getElementById('item-list');
  document.getElementById('empty-msg').style.display=cartItems.length?'none':'';
  [...ul.querySelectorAll('li:not(#empty-msg)')].forEach(l=>l.remove());
  cartItems.forEach(it=>{
    const li=document.createElement('li');
    li.innerHTML='<span class="iname">'+it.name+'</span><span class="iprice">&#8377;'+it.price+'</span>';
    ul.appendChild(li);
  });
}

function flashCard(){
  const c=document.getElementById('scan-card');
  c.style.borderColor='var(--accent)';c.style.boxShadow='0 0 24px rgba(0,255,136,.22)';
  setTimeout(()=>{c.style.borderColor='';c.style.boxShadow='';},900);
}

function updateUI(d){
  document.getElementById('last-item').textContent=d.lastItem;
  document.getElementById('last-price').textContent='\u20B9'+d.lastPrice;
  document.getElementById('last-badge').textContent=d.lastPrice>0?'ADDED':'NONE';
  document.getElementById('total-items').textContent=d.totalItems;
  document.getElementById('grand-total').textContent='\u20B9'+d.totalPrice;
  document.getElementById('pay-amount').textContent=d.totalPrice;
  document.getElementById('pay-btn').disabled=d.totalPrice===0;
  document.getElementById('clear-btn').disabled=d.totalItems===0;
}

async function poll(){
  try{
    const r=await fetch('/data');const d=await r.json();
    if(d.totalItems>prevItems){cartItems.push({name:d.lastItem,price:d.lastPrice});renderList();flashCard();}
    updateUI(d);
    prevItems=d.totalItems;prevTotal=d.totalPrice;prevLast=d.lastItem;prevPrice=d.lastPrice;
  }catch(e){}
}
setInterval(poll,1500);poll();

async function resetCart(){
  try{
    await fetch('/reset');
    cartItems=[];prevItems=0;prevTotal=0;prevLast='-';prevPrice=0;
    renderList();updateUI({lastItem:'-',lastPrice:0,totalItems:0,totalPrice:0});
    showToast('\u2713 Cart reset!');
  }catch(e){}
}

// ⚠️ Replace YOUR_UPI_ID with your real UPI ID
document.getElementById('pay-btn').addEventListener('click',()=>{
  const upiId='YOUR_UPI_ID';
  window.location.href='upi://pay?pa='+upiId+'&pn='+encodeURIComponent('SmartCart')+'&am='+prevTotal+'&cu=INR&tn='+encodeURIComponent('SmartCart Payment');
});

document.addEventListener('visibilitychange',()=>{
  if(document.visibilityState==='visible'&&prevTotal>0) resetCart();
});

document.getElementById('clear-btn').addEventListener('click',()=>{
  if(confirm('Clear the entire cart?')) resetCart();
});

function showToast(msg){
  const t=document.getElementById('toast');t.textContent=msg;
  t.classList.add('show');setTimeout(()=>t.classList.remove('show'),3000);
}
</script>
</body>
</html>)rawhtml";
  return html;
}

// ── JSON snapshot ──────────────────────────────────────────
String getJSON() {
  String j  = "{";
  j += "\"lastItem\":\""  + lastItem          + "\",";
  j += "\"lastPrice\":"   + String(lastPrice)  + ",";
  j += "\"totalItems\":"  + String(totalItems) + ",";
  j += "\"totalPrice\":"  + String(totalPrice);
  j += "}";
  return j;
}

// ============================================================
//  SETUP
// ============================================================
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);  // fix brownout

  Serial.begin(115200);
  Wire.begin(26, 27);
  u8g2.begin();
  mfrc522.PCD_Init();

  WiFi.softAP(ssid, password);
  Serial.println("AP IP: " + WiFi.softAPIP().toString());

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(200, "text/html", getHTML());
  });
  server.on("/data", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(200, "application/json", getJSON());
  });
  server.on("/reset", HTTP_GET, [](AsyncWebServerRequest *request){
    totalPrice = 0; totalItems = 0; lastItem = "-"; lastPrice = 0;
    updateOLED();
    request->send(200, "text/plain", "OK");
  });

  server.begin();
  updateOLED();
}

// ============================================================
//  LOOP
// ============================================================
void loop() {
  // Refresh OLED every 500ms for blinking "SCAN ->" prompt
  static unsigned long lastOLEDRefresh = 0;
  if (totalItems == 0 && millis() - lastOLEDRefresh > 500) {
    lastOLEDRefresh = millis();
    updateOLED();
  }

  if (!mfrc522.PICC_IsNewCardPresent()) return;
  if (!mfrc522.PICC_ReadCardSerial())   return;

  String uidStr = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) uidStr += "0";
    uidStr += String(mfrc522.uid.uidByte[i], HEX);
  }
  uidStr.toUpperCase();

  if (millis() - lastScanTime < 1000) return;
  lastScanTime = millis();

  // ── UID Mapping ───────────────────────────────────────────
  if      (uidStr == "D3D37631") { lastItem = "Apple";   lastPrice = 30;  }
  else if (uidStr == "53EA0E31") { lastItem = "Rice";    lastPrice = 60;  }
  else if (uidStr == "B3C91B31") { lastItem = "Oil";     lastPrice = 120; }
  else                           { lastItem = "Unknown"; lastPrice = 0;   }

  if (lastPrice > 0) {
    totalItems++;
    totalPrice += lastPrice;
  }

  updateOLED();
  mfrc522.PICC_HaltA();
}
