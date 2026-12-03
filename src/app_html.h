// SoundMind Plant Station - phone app (served at "/")
// Single file, no internet needed: Home / Plant / Rules / History / Settings.
#pragma once
#include <Arduino.h>

const char APP_HTML[] PROGMEM = R"APP(<!doctype html><html lang=en><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name=theme-color content="#2f9e6b"><meta name=apple-mobile-web-app-capable content=yes>
<meta name=apple-mobile-web-app-status-bar-style content=default><meta name=apple-mobile-web-app-title content=SoundMind>
<link rel=manifest href=/manifest.json><link rel=apple-touch-icon href=/icon.png><link rel=icon href=/icon.png>
<title>SoundMind</title>
<style>
:root{--bg:#f2f5f1;--card:#fff;--card2:#f5f7f4;--ink:#122019;--sub:#5f6e66;--mute:#98a69e;--line:rgba(18,32,25,.08);--line2:rgba(18,32,25,.16);
--track:rgba(18,32,25,.08);--glass:rgba(255,255,255,.84);
--acc:#2f9e6b;--accs:rgba(47,158,107,.12);--ok:#2f9e6b;--oks:rgba(47,158,107,.13);--warn:#d07a12;--warns:rgba(222,140,30,.15);
--bad:#d0463f;--bads:rgba(208,70,63,.12);--info:#2f7fc4;--infos:rgba(47,127,196,.13);--vio:#7c4dea;--vios:rgba(124,77,234,.13);--sun:#d99a00}
@media(prefers-color-scheme:dark){:root{--bg:#0b110e;--card:#141c18;--card2:#1b2520;--ink:#e7f0ea;--sub:#a0b2a7;--mute:#64766b;
--line:rgba(255,255,255,.07);--line2:rgba(255,255,255,.15);--track:rgba(255,255,255,.08);--glass:rgba(17,24,20,.84);
--acc:#45c08a;--accs:rgba(69,192,138,.15);--ok:#45c08a;--oks:rgba(69,192,138,.15);--warn:#f0a53a;--warns:rgba(240,165,58,.16);
--bad:#f06a62;--bads:rgba(240,106,98,.15);--info:#5ea9ee;--infos:rgba(94,169,238,.15);--vio:#a585ff;--vios:rgba(165,133,255,.16);--sun:#f2c23a}}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{background:var(--bg)}
body{margin:0;font:15px/1.45 -apple-system,BlinkMacSystemFont,"SF Pro Text","Segoe UI",Roboto,system-ui,sans-serif;color:var(--ink);-webkit-font-smoothing:antialiased}
button{font:inherit;color:inherit}
[hidden]{display:none!important}
.wrap{max-width:560px;margin:0 auto;padding:calc(14px + env(safe-area-inset-top)) 16px calc(104px + env(safe-area-inset-bottom))}
.top{display:flex;align-items:center;gap:12px;margin:4px 2px 18px}
.logo{width:42px;height:42px;border-radius:13px;background:var(--acc);color:#fff;display:grid;place-items:center;flex:none}
.brand b{display:block;font-size:17px;letter-spacing:-.01em}.brand span{font-size:12.5px;color:var(--sub)}
.live{margin-left:auto;display:flex;align-items:center;gap:7px;font-size:12.5px;font-weight:600;color:var(--sub);background:var(--card);padding:7px 12px;border-radius:99px;border:1px solid var(--line)}
.live i{width:8px;height:8px;border-radius:50%;background:var(--ok);animation:pulse 2s infinite}
.live.off i{background:var(--bad);animation:none}
@keyframes pulse{0%{box-shadow:0 0 0 0 var(--oks)}70%{box-shadow:0 0 0 8px transparent}100%{box-shadow:0 0 0 0 transparent}}
.page{animation:fade .28s ease}
@keyframes fade{from{opacity:0;transform:translateY(6px)}}
.card{background:var(--card);border-radius:22px;padding:18px;border:1px solid var(--line);margin-bottom:12px}
.sec{font-size:12.5px;text-transform:uppercase;letter-spacing:.07em;color:var(--sub);margin:24px 6px 9px;font-weight:700}
.ph{font-size:28px;font-weight:750;letter-spacing:-.025em;margin:0 2px}
.psub{color:var(--sub);margin:2px 2px 18px;font-size:14px}
.ico{width:38px;height:38px;border-radius:12px;display:grid;place-items:center;flex:none}
.t-ok{color:var(--ok);background:var(--oks)}.t-warn{color:var(--warn);background:var(--warns)}.t-bad{color:var(--bad);background:var(--bads)}
.t-info{color:var(--info);background:var(--infos)}.t-vio{color:var(--vio);background:var(--vios)}.t-mute{color:var(--sub);background:var(--card2)}.t-sun{color:var(--sun);background:var(--warns)}
.pill{display:inline-flex;align-items:center;gap:5px;font-size:12px;font-weight:650;padding:4px 10px;border-radius:99px;white-space:nowrap}
/* home */
.hero{display:flex;gap:18px;align-items:center;padding:20px;border-color:transparent;transition:background .4s}
.hero.l0{background:var(--oks)}.hero.l1{background:var(--warns)}.hero.l2{background:var(--bads)}
.ring{position:relative;width:116px;height:116px;flex:none}.ring svg{transform:rotate(-90deg);display:block}
.ring circle{transition:stroke-dashoffset .9s cubic-bezier(.2,.8,.2,1),stroke .4s}
.ring .c{position:absolute;inset:0;display:grid;place-content:center;text-align:center}
.ring b{font-size:28px;font-weight:750;letter-spacing:-.03em;line-height:1;font-variant-numeric:tabular-nums}
.ring small{font-size:11px;color:var(--sub);margin-top:4px;font-weight:600}
.eyebrow{font-size:11.5px;font-weight:750;text-transform:uppercase;letter-spacing:.08em}
.l0 .eyebrow{color:var(--ok)}.l1 .eyebrow{color:var(--warn)}.l2 .eyebrow{color:var(--bad)}
.hero h1{font-size:25px;margin:3px 0 6px;letter-spacing:-.025em;line-height:1.12}
.hero p{margin:0;color:var(--sub);font-size:14px}
.hint{display:flex;align-items:center;gap:12px;padding:13px 14px;font-size:13.5px}
.hint>div:not(.ico){flex:1}.hint b{display:block;font-size:14px}
.qa{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-bottom:12px}
.act{all:unset;box-sizing:border-box;cursor:pointer;background:var(--card);border:1px solid var(--line);border-radius:22px;padding:16px;display:flex;flex-direction:column;gap:12px;transition:transform .15s,background .3s,color .3s}
.act:active{transform:scale(.97)}
.act b{font-size:15.5px;display:block}.act span{font-size:12.5px;color:var(--sub)}
.act .ico{width:44px;height:44px;border-radius:14px}
.act.on{border-color:transparent;color:#fff}.act.on span{color:rgba(255,255,255,.86)}.act.on .ico{background:rgba(255,255,255,.2);color:#fff}
.act.mist.on{background:var(--info)}.act.light.on{background:var(--vio)}
.act.mist.on .ico svg{animation:breathe 1.4s ease-in-out infinite}
@keyframes breathe{50%{transform:translateY(-2px) scale(1.08)}}
.tiles{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.tile{background:var(--card);border:1px solid var(--line);border-radius:22px;padding:16px}
.tt{display:flex;align-items:center;justify-content:space-between;gap:8px}.tt .ico{width:34px;height:34px;border-radius:11px}
.lbl{font-size:13px;color:var(--sub);margin-top:14px}
.val{font-size:30px;font-weight:750;letter-spacing:-.035em;line-height:1.15;font-variant-numeric:tabular-nums}
.val small{font-size:15px;font-weight:650;color:var(--sub);margin-left:2px;letter-spacing:0}
.row{display:flex;align-items:center;gap:12px;padding:13px 0;border-top:1px solid var(--line)}
.row:first-child{border-top:0;padding-top:0}.row:last-child{padding-bottom:0}
.tx{flex:1;min-width:0}.tx b{display:block;font-size:14.5px}.tx span{font-size:13px;color:var(--sub)}
.rt{font-size:12.5px;color:var(--mute);text-align:right;white-space:nowrap}
.foot{text-align:center;font-size:12.5px;color:var(--mute);margin:16px 0 0}
/* rules */
.rule-h{display:flex;align-items:center;gap:12px}.rule-h b{flex:1;font-size:16.5px;letter-spacing:-.01em}
.sent{font-size:16px;line-height:2.35;margin:12px 0 0}
.sent.s2{font-size:14.5px;color:var(--sub);line-height:2.2;margin-top:4px}
.dim .sent,.dim .sws,.dim .strip,.dim .lbl2,.dim input[type=range]{opacity:.42;pointer-events:none}
.pin{appearance:none;-webkit-appearance:none;-moz-appearance:textfield;border:0;font:inherit;font-weight:750;color:var(--acc);background:var(--accs);border-radius:10px;padding:3px 8px;text-align:center;width:3.4em;outline:none;font-variant-numeric:tabular-nums}
.pin:focus{box-shadow:0 0 0 2px var(--acc)}
.pin::-webkit-inner-spin-button,.pin::-webkit-outer-spin-button{-webkit-appearance:none;margin:0}
select.pin{width:auto;padding:3px 10px;cursor:pointer}
.sw{position:relative;width:50px;height:30px;flex:none;display:inline-block}
.sw input{opacity:0;position:absolute;inset:0;margin:0;cursor:pointer;z-index:1;width:100%;height:100%}
.sw span{position:absolute;inset:0;border-radius:99px;background:var(--line2);transition:background .2s}
.sw span::after{content:"";position:absolute;top:3px;left:3px;width:24px;height:24px;border-radius:50%;background:#fff;box-shadow:0 1px 3px rgba(0,0,0,.25);transition:transform .22s cubic-bezier(.3,.7,.3,1.3)}
.sw input:checked+span{background:var(--acc)}.sw input:checked+span::after{transform:translateX(20px)}
.note{font-size:12.5px;color:var(--sub);display:flex;gap:9px;align-items:flex-start;margin-top:14px;padding-top:13px;border-top:1px solid var(--line)}
.note svg{flex:none;margin-top:1px}
.banner{display:flex;align-items:center;gap:10px;background:var(--infos);color:var(--info);border-radius:14px;padding:10px 12px;margin-top:12px;font-size:13.5px;font-weight:600}
.banner span{flex:1}
.lbl2{display:flex;justify-content:space-between;font-size:13.5px;color:var(--sub);margin-top:16px;font-weight:600}
.lbl2 em{font-style:normal;color:var(--ink)}
.sws{display:flex;gap:12px;flex-wrap:wrap;margin:10px 0 2px}
.swb{all:unset;cursor:pointer;width:40px;height:40px;border-radius:50%;position:relative;box-shadow:inset 0 0 0 1px rgba(0,0,0,.12);transition:transform .15s}
.swb:active{transform:scale(.9)}
.swb.on::after{content:"";position:absolute;inset:-5px;border-radius:50%;border:2.5px solid var(--acc)}
.swb input{opacity:0;position:absolute;inset:0;width:100%;height:100%;cursor:pointer;border:0;padding:0}
.strip{display:flex;justify-content:space-between;align-items:center;background:#0a0f0c;border-radius:16px;padding:14px 16px;margin-top:14px}
.strip i{width:11px;height:11px;border-radius:50%;transition:all .3s}
input[type=range]{width:100%;accent-color:var(--acc);margin:10px 0 0;height:24px}
/* history */
.seg{display:flex;background:var(--card2);border:1px solid var(--line);border-radius:13px;padding:3px;gap:3px;margin-bottom:12px}
.seg button{all:unset;flex:1;text-align:center;padding:8px 0;border-radius:10px;font-size:13.5px;font-weight:650;color:var(--sub);cursor:pointer}
.seg button.on{background:var(--card);color:var(--ink);box-shadow:0 1px 3px rgba(0,0,0,.1)}
.ch-h{display:flex;justify-content:space-between;align-items:flex-start;margin-bottom:10px;gap:10px}
.ch-h b{font-size:15px}.ch-s{font-size:12.5px;color:var(--sub);margin-top:1px}
.ch-v{font-size:25px;font-weight:750;text-align:right;font-variant-numeric:tabular-nums;letter-spacing:-.03em;line-height:1.1}
.ch-v small{font-size:13px;color:var(--sub);font-weight:650;margin-left:1px}
svg.chart{width:100%;height:auto;display:block;touch-action:pan-y;overflow:visible}
svg.chart text{font-size:9.5px;fill:var(--mute);font-family:inherit}
.legend{display:flex;gap:14px;font-size:12.5px;color:var(--sub);margin-bottom:10px;flex-wrap:wrap}
.legend i{display:inline-block;width:10px;height:10px;border-radius:3px;margin-right:6px;vertical-align:-1px}
.empty{text-align:center;padding:34px 22px}
.empty .ico{width:60px;height:60px;border-radius:20px;margin:0 auto 14px}
.empty b{font-size:17px;display:block}.empty p{color:var(--sub);font-size:14px;margin:6px 0 0}
/* settings */
.srow{display:flex;align-items:center;gap:12px;padding:13px 0;border-top:1px solid var(--line)}
.srow:first-child{border-top:0;padding-top:0}.srow:last-child{padding-bottom:0}
.k{flex:1;font-size:14.5px;min-width:0}.k small{display:block;font-size:12.5px;color:var(--sub)}
.v{color:var(--sub);font-size:14px;text-align:right}
.btn{all:unset;box-sizing:border-box;cursor:pointer;text-align:center;font-weight:650;font-size:14px;padding:11px 14px;border-radius:13px;background:var(--accs);color:var(--acc);transition:transform .12s;display:inline-flex;align-items:center;justify-content:center;gap:7px}
.btn:active{transform:scale(.97)}
.btn.solid{background:var(--acc);color:#fff}.btn.danger{background:var(--bads);color:var(--bad)}.btn.ghost{background:var(--card2);color:var(--ink)}
.btn.sm{padding:7px 12px;font-size:13px;border-radius:10px}
.btns{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:12px}
.steps{list-style:none;margin:12px 0 0;padding:0;counter-reset:s}
.steps li{counter-increment:s;display:flex;gap:10px;align-items:center;font-size:13.5px;color:var(--sub);margin-top:8px}
.steps li::before{content:counter(s);width:22px;height:22px;border-radius:50%;background:var(--card2);color:var(--ink);font-weight:700;font-size:12px;display:grid;place-items:center;flex:none}
.calnow{display:flex;align-items:baseline;gap:8px;margin-top:12px}.calnow b{font-size:26px;letter-spacing:-.03em;font-variant-numeric:tabular-nums}
.calnow span{font-size:12.5px;color:var(--mute)}
.tin{flex:1;min-width:0;font:inherit;padding:10px 12px;border-radius:12px;border:1px solid var(--line2);background:var(--card2);color:var(--ink);outline:none}
.tin:focus{border-color:var(--acc)}
.bars{display:inline-flex;align-items:flex-end;gap:2px;height:14px;margin-right:6px;vertical-align:-2px}
.bars i{width:3px;border-radius:1px;background:var(--line2)}.bars i.f{background:var(--acc)}
/* plant */
.rgrid{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.rc{all:unset;box-sizing:border-box;cursor:pointer;background:var(--card);border:1px solid var(--line);border-radius:18px;padding:14px;display:flex;flex-direction:column;gap:9px;transition:transform .15s}
.rc:active{transform:scale(.97)}.rc.on{border:2px solid var(--acc);padding:13px}
.rc b{font-size:14.5px;display:block}.rc span{font-size:12px;color:var(--sub);line-height:1.35;display:block;margin-top:2px}
.rc .ico{width:36px;height:36px;border-radius:11px}
.tl{display:flex;gap:4px;margin:16px 0 6px}
.tl div{height:8px;border-radius:4px;background:var(--track);position:relative;overflow:hidden}
.tl div.done{background:var(--acc)}.tl div i{position:absolute;top:0;bottom:0;left:0;background:var(--acc)}
.tln{display:flex;gap:4px;font-size:11px;color:var(--mute)}
.tln span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.tln span.on{color:var(--ink);font-weight:700}
.pnote{font-size:13px;color:var(--sub);margin-top:12px}
.trow{padding:12px 0;border-top:1px solid var(--line)}.trow:first-child{border-top:0;padding-top:0}.trow:last-child{padding-bottom:0}
.trh{display:flex;justify-content:space-between;gap:10px;font-size:13.5px;margin-bottom:9px}
.trh b{font-weight:650}.trh span{color:var(--sub);text-align:right}
.tbar{position:relative;height:10px;border-radius:5px;background:var(--track)}
.tbar .bd{position:absolute;top:0;bottom:0;border-radius:5px;background:var(--oks);box-shadow:inset 0 0 0 1.5px var(--ok)}
.tbar .dt{position:absolute;top:-4px;width:18px;height:18px;margin-left:-9px;border-radius:50%;border:3px solid var(--card)}
.rdel{all:unset;cursor:pointer;font-size:12px;font-weight:650;color:var(--bad);margin-top:6px;display:inline-block}
.rc .mine{color:var(--acc);font-weight:650;display:inline;margin:0}
.code{font:12px/1.5 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;background:var(--card2);border:1px solid var(--line);padding:10px 12px;border-radius:12px;word-break:break-all;margin-top:10px;color:var(--ink)}
.tv{font-weight:750;color:var(--acc);background:var(--accs);border-radius:10px;padding:3px 8px;font-variant-numeric:tabular-nums}
/* chrome */
nav.tabs{position:fixed;left:0;right:0;bottom:0;background:var(--glass);backdrop-filter:saturate(180%) blur(18px);-webkit-backdrop-filter:saturate(180%) blur(18px);border-top:1px solid var(--line);padding:7px 8px calc(7px + env(safe-area-inset-bottom));z-index:9}
nav .in{display:flex;max-width:560px;margin:0 auto;justify-content:space-around}
.tab{all:unset;cursor:pointer;display:flex;flex-direction:column;align-items:center;gap:3px;font-size:11px;font-weight:650;color:var(--mute);padding:5px 8px;border-radius:12px;transition:color .2s}
.tab.on{color:var(--acc)}
.tab svg{transition:transform .2s}.tab.on svg{transform:translateY(-1px)}
#toast{position:fixed;left:50%;bottom:calc(88px + env(safe-area-inset-bottom));transform:translate(-50%,16px);opacity:0;background:var(--ink);color:var(--bg);padding:11px 18px;border-radius:99px;font-size:14px;font-weight:650;transition:all .25s cubic-bezier(.2,.8,.2,1);pointer-events:none;z-index:10;display:flex;gap:8px;align-items:center;white-space:nowrap;box-shadow:0 8px 24px rgba(0,0,0,.18)}
#toast.show{opacity:1;transform:translate(-50%,0)}
@media(max-width:370px){.hero{flex-direction:column;text-align:center}.val{font-size:26px}}
@media(prefers-reduced-motion:reduce){*{animation:none!important;transition:none!important}}
</style></head><body><div class=wrap>

<header class=top><div class=logo data-i="leaf:23"></div><div class=brand><b>SoundMind</b><span>Plant station</span></div>
<div class=live id=live><i></i><span>Live</span></div></header>

<!-- ============ HOME ============ -->
<section class=page id=home>
<div class="card hero l0" id=hero>
 <div class=ring><svg width=116 height=116 viewBox="0 0 116 116"><circle cx=58 cy=58 r=49 fill=none stroke-width=11 style="stroke:var(--track)"/>
 <circle id=ringp cx=58 cy=58 r=49 fill=none stroke-width=11 stroke-linecap=round stroke-dasharray=307.9 stroke-dashoffset=307.9 style="stroke:var(--ok)"/></svg>
 <div class=c><b id=soilv>--</b><small>soil moisture</small></div></div>
 <div><div class=eyebrow>Plant health</div><h1 id=headline>Connecting&hellip;</h1><p id=detail>Getting the latest readings.</p></div>
</div>
<div class="card hint" id=pwhint hidden><div class="ico t-warn" data-i="shield:19"></div><div><b>Choose your own password</b><span>The station still uses the default one.</span></div>
<button class="btn sm solid" onclick="go('settings');setTimeout(()=>$('#secCard').scrollIntoView({behavior:'smooth'}),50)">Set it</button></div>
<div class="card hint" id=autohint hidden><div class="ico t-warn" data-i="alert:19"></div><div><b id=autoT>Not automatic</b><span id=autoS></span></div>
<button class="btn sm solid" onclick="makeAuto()">Make automatic</button></div>
<div class="card hint" id=evhint hidden><div class="ico t-ok" data-i="sprout:19"></div><div><b>Plant update</b><span id=evT></span></div>
<button class="btn sm ghost" id=evX>OK</button></div>
<div class="card hint" id=calhint hidden><div class="ico t-info" data-i="target:19"></div><div><b>Calibrate the soil sensor</b>Two taps make the moisture reading accurate.</div>
<button class="btn sm" onclick="go('settings')">Set up</button></div>
<div class=qa>
 <button class="act mist" id=qMist><div class="ico t-info" data-i="fog:23"></div><div><b id=qMistT>Mist now</b><span id=qMistS>20 s burst</span></div></button>
 <button class="act light" id=qLight><div class="ico t-vio" data-i="bulb:23"></div><div><b>Grow light</b><span id=qLightS>Automatic</span></div></button>
</div>
<div class=tiles id=tiles></div>
<div class=sec>Right now</div>
<div class=card id=activity></div>
<p class=foot id=foot></p>
</section>

<!-- ============ PLANT ============ -->
<section class=page id=plant hidden>
<div class=ph>Plant</div><p class=psub>Pick a recipe. The station follows its targets and moves through the growth stages by itself.</p>
<div class=card id=pHero></div>
<div class="card hint" id=pAuto hidden><div class="ico t-warn" data-i="alert:19"></div><div><b id=pAutoT>Not automatic</b><span id=pAutoS></span></div>
<button class="btn sm solid" onclick="makeAuto()">Make automatic</button></div>
<div class=qa id=pStats></div>
<div class=sec>Targets right now</div>
<div class=card id=pTargets></div>
<div class=sec>Recipes</div>
<div class=rgrid id=pList></div>
<div class=card id=pCustom hidden style="margin-top:12px">
 <div class=rule-h><div class="ico t-mute" data-i="cog:20"></div><b>Your custom recipe</b></div>
 <div class=sent>Soil moisture between <input class=pin type=number inputmode=numeric data-c=c_soil_lo min=0 max=100> and <input class=pin type=number inputmode=numeric data-c=c_soil_hi min=0 max=100>%.</div>
 <div class=sent>Air humidity between <input class=pin type=number inputmode=numeric data-c=c_hum_lo min=0 max=100> and <input class=pin type=number inputmode=numeric data-c=c_hum_hi min=0 max=100>%.</div>
 <div class=sent>Temperature between <input class=pin type=number inputmode=numeric data-c=c_temp_lo min=0 max=50> and <input class=pin type=number inputmode=numeric data-c=c_temp_hi min=0 max=50> &deg;C.</div>
 <div class=sent>Grow light <input class=pin type=number inputmode=numeric data-c=c_light min=0 max=24> hours a day.</div>
</div>
<p class=foot>Soil readings are most accurate after calibration in Settings.</p>
</section>

<!-- ============ RULES ============ -->
<section class=page id=rules hidden>
<div class=ph>Rules</div><p class=psub>How the station reaches your recipe's targets. Changes save straight away.</p>

<div class=card id=rMist>
 <div class=rule-h><div class="ico t-info" data-i="fog:20"></div><b>Mist</b><label class=sw><input type=checkbox data-sw=mist aria-label="Mist rule"><span></span></label></div>
 <div class=sent><b>Cool down:</b> above <span class=tv id=rTHi>--</span>, mist <input class=pin type=number inputmode=numeric data-k=cool_on_s min=2 max=60> s, wait
 <input class=pin type=number inputmode=numeric data-k=cool_gap_s min=20 max=900 style="width:3.9em"> s and check again.</div>
 <div class=sent><b>Raise humidity:</b> below <span class=tv id=rHLo>--</span>, spray <input class=pin type=number inputmode=numeric data-k=mist_on_s min=3 max=600> s, then rest
 <input class=pin type=number inputmode=numeric data-k=mist_gap_s min=10 max=3600 style="width:3.9em"> s and check again.</div>
 <div class="sent s2">Always stops when air reaches <span class=tv id=rHHi>--</span>. At most <input class=pin type=number inputmode=numeric data-k=mist_day_m min=0 max=240> min a day &middot; 0 = no limit.</div>
 <div class=srow style="margin-top:8px"><div class=k>Pause at night<small>From <select class=pin data-k=night_from id=selNF></select> to <select class=pin data-k=night_to id=selNT></select>. Wet leaves overnight invite fungus.</small></div>
 <label class=sw><input type=checkbox data-k=night aria-label="Pause mist at night"><span></span></label></div>
 <div class=banner id=mistManual hidden><span>Mist is switched on by hand</span><button class="btn sm" onclick="ctl('mist=auto','Mist back on auto')">Back to auto</button></div>
 <div class=note><span data-i="shield:15"></span><span id=rMistNote>Temperature and humidity limits come from your recipe on the Plant tab. Mist started by hand always stops after 10 minutes.</span></div>
</div>

<div class=card id=rLight>
 <div class=rule-h><div class="ico t-vio" data-i="bulb:20"></div><b>Grow light</b><label class=sw><input type=checkbox data-sw=led aria-label="Grow light rule"><span></span></label></div>
 <div class=sent>Turn on when sunlight is below <input class=pin type=number inputmode=numeric data-k=led_light min=0 max=100>%, from
 <select class=pin data-k=led_start id=selFrom></select> for <span class=tv id=rLH>--</span> <span id=rLTo></span>.</div>
 <div class=banner id=lightManual hidden><span>Light is switched on by hand</span><button class="btn sm" onclick="ctl('led=auto','Light back on auto')">Back to auto</button></div>
 <div class=lbl2><span>Colour</span><em id=swName>Grow</em></div>
 <div class=sws id=sws></div>
 <div class=lbl2><span>Brightness</span><em id=brightv>47%</em></div>
 <input type=range min=5 max=255 step=1 data-k=led_bright aria-label=Brightness>
 <div class=strip id=strip aria-hidden=true></div>
 <div class=note><span data-i="sun:15"></span>Light hours per day come from your recipe and change with each growth stage.</div>
</div>
</section>

<!-- ============ HISTORY ============ -->
<section class=page id=history hidden>
<div class=ph>History</div><p class=psub id=histSub>A reading is saved every 5 minutes.</p>
<div class=seg id=rangeSeg><button data-r=72>6 hours</button><button data-r=144>12 hours</button><button data-r=288 class=on>24 hours</button></div>
<div class="card empty" id=histEmpty hidden><div class="ico t-ok" data-i="chart:28"></div><b>Collecting readings</b>
<p>A new point is saved every 5 minutes, so the graphs fill in over the day. History starts again if the plant station restarts.</p></div>
<div id=charts></div>
</section>

<!-- ============ SETTINGS ============ -->
<section class=page id=settings hidden>
<div class=ph>Settings</div><p class=psub>Sensors, connection and device.</p>

<div class=sec>Sensor calibration</div>
<div class=card>
 <div class=rule-h><div class="ico t-ok" data-i="leaf:20"></div><b>Soil moisture</b><span class=pill id=calSoilChip></span></div>
 <div class=calnow><b id=calSoilPct>--</b><span id=calSoilRaw></span></div>
 <ol class=steps><li>Hold the probe in dry air, then tap <b>&nbsp;Set dry</b></li><li>Push it into wet soil or a cup of water, then tap <b>&nbsp;Set wet</b></li></ol>
 <div class=btns><button class=btn onclick="cal('soil_dry','Dry point saved')">Set dry</button><button class=btn onclick="cal('soil_wet','Wet point saved')">Set wet</button></div>
 <div style="text-align:center;margin-top:10px"><button class="btn sm ghost" onclick="if(confirm('Reset soil calibration?'))cal('soil_reset','Soil calibration reset')">Reset</button></div>
</div>
<div class=card>
 <div class=rule-h><div class="ico t-info" data-i="rain:20"></div><b>Rain sensor</b><span class=pill id=calRainChip></span></div>
 <div class=calnow><b id=calRainPct>--</b><span id=calRainRaw></span></div>
 <ol class=steps><li>Wipe the plate dry, then tap <b>&nbsp;Set dry</b></li><li>Wet the whole plate, then tap <b>&nbsp;Set wet</b></li></ol>
 <div class=btns><button class=btn onclick="cal('rain_dry','Dry point saved')">Set dry</button><button class=btn onclick="cal('rain_wet','Wet point saved')">Set wet</button></div>
 <div style="text-align:center;margin-top:10px"><button class="btn sm ghost" onclick="if(confirm('Reset rain calibration?'))cal('rain_reset','Rain calibration reset')">Reset</button></div>
</div>

<div class=sec>Mist maker</div>
<div class=card><div class=srow><div class=k>Invert relay<small>Turn on only if the mist runs when it should be off</small></div>
<label class=sw><input type=checkbox data-k=relay_inv aria-label="Invert relay"><span></span></label></div></div>

<div class=sec>Connection</div>
<div class=card>
 <div class=srow><div class="ico t-ok" data-i="wifi:18"></div><div class=k>Wi-Fi</div><div class=v id=wifiV>--</div></div>
 <div class=srow><div class="ico t-mute" data-i="link:18"></div><div class=k>Address</div><div class=v id=ipV>--</div></div>
 <div class=srow><div class="ico t-mute" data-i="chip:18"></div><div class=k>MQTT / Home Assistant</div><span class=pill id=mqttChip>--</span></div>
 <div class=srow><input class=tin id=mqttIn inputmode=decimal placeholder="e.g. 192.168.1.10" aria-label="MQTT broker address">
 <button class="btn sm" onclick="saveBroker()">Save</button></div>
</div>

<div class=sec id=secSec>Security</div>
<div class=card id=httpsCard hidden>
 <div class=rule-h><div class="ico t-ok" data-i="shield:20"></div><b>Secure address (HTTPS)</b><span class=pill id=httpsChip></span></div>
 <p style="font-size:13px;color:var(--sub);margin:8px 0 0">The plant station encrypts the app with its own certificate authority, made on the board. No internet needed. <b>Trust this station</b> once per device and the browser warning goes away; MCP clients need it too.</p>
 <div class=code id=httpsUrl></div>
 <div class=btns><a class="btn solid" href=/ca.crt download=plantstation-ca.crt><span data-i="shield:16"></span>Trust this station</a><a class="btn ghost" id=httpsGo href=#>Open secure app</a></div>
 <details style="margin-top:12px;font-size:13px;color:var(--sub)"><summary style="cursor:pointer;color:var(--ink);font-weight:650">How to install it</summary>
 <ol class=steps style="margin-top:8px">
 <li><b>Windows:</b>&nbsp;open the file → Install Certificate → Current User → "Trusted Root Certification Authorities"</li>
 <li><b>Android:</b>&nbsp;Settings → Security → Encryption → Install a certificate → CA certificate</li>
 <li><b>iPhone:</b>&nbsp;open the file in Safari → Settings → Profile Downloaded → Install, then General → About → Certificate Trust Settings → turn it on</li>
 <li><b>Mac:</b>&nbsp;open it in Keychain Access → System → double-click → Trust → Always Trust</li>
 </ol>
 <p style="margin:10px 0 0">It can only vouch for plantstation.local and home-network addresses. Check the fingerprint matches:</p>
 <div class=code id=caFp style="font-size:11px">--</div></details>
</div>
<div class=card id=secCard>
 <div class=rule-h><div class="ico t-ok" data-i="shield:20"></div><b>Admin password</b><span class=pill id=pwChip></span></div>
 <p style="font-size:13px;color:var(--sub);margin:8px 0 0">Used for updates, restart, Forget Wi-Fi and the MCP link page. Pick something easy to remember, 8 to 32 characters.</p>
 <div class=srow style="margin-top:10px"><input class=tin id=pwOld type=password autocomplete=current-password placeholder="Current password" aria-label="Current password"></div>
 <div class=srow><input class=tin id=pwNew type=password autocomplete=new-password placeholder="New password" aria-label="New password"></div>
 <div class=srow><input class=tin id=pwNew2 type=password autocomplete=new-password placeholder="New password again" aria-label="New password again"></div>
 <p id=pwErr style="font-size:13px;color:var(--bad);margin:6px 0 0" hidden></p>
 <button class="btn solid" style="width:100%;margin-top:10px" onclick="changePw()">Change password</button>
 <div class=note><span data-i="restart:15"></span>Forgot it? Hold the BOOT button on the board for 3 to 8 seconds, then let go: the password goes back to <b>&nbsp;soundmind</b>.</div>
</div>

<div class=sec>AI assistant (MCP)</div>
<div class=card>
 <div class=srow><div class="ico t-vio" data-i="chip:18"></div><div class=k>MCP server<small>Lets Claude or another AI assistant read stats, add recipes and change rules. Home Wi-Fi only.</small></div></div>
 <div class=srow><div class=k>Address</div><div class=v id=mcpUrl>--</div></div>
 <div class=srow><div class=k>MCP link<small>One private link with the token inside. Add it to Claude to connect. Opens after the admin login.</small></div></div>
 <div class=btns><a class="btn solid" href=/mcp-token><span data-i="link:16"></span>Get MCP link</a><a class="btn ghost" href="https://github.com/ZhadowValker/soundmind-plant-station#ai-assistant-mcp" target=_blank rel=noopener>Setup guide</a></div>
</div>

<div class=sec id=installSec>Install the app</div>
<div class=card id=installCard><div class=srow><div class="ico t-ok" data-i="phone:18"></div>
<div class=k>Add to your home screen<small><b>iPhone:</b> tap Share, then Add to Home Screen.<br><b>Android:</b> tap &#8942;, then Add to Home screen.</small></div></div></div>

<div class=sec>Device</div>
<div class=card>
 <div class=srow><div class=k>Firmware</div><div class=v id=fwV>--</div></div>
 <div class=srow><div class=k>Running for</div><div class=v id=upV>--</div></div>
 <div class=srow><div class=k>Device ID</div><div class=v id=idV>--</div></div>
 <div class=btns><a class="btn ghost" href=/update><span data-i="upload:16"></span>Update</a><button class="btn ghost" onclick="if(confirm('Restart the plant station?'))location.href='/api/restart'"><span data-i="restart:16"></span>Restart</button></div>
 <button class="btn danger" style="width:100%;margin-top:8px" onclick="if(confirm('Forget Wi-Fi? You will need to pair it again with the QR code on the screen.'))location.href='/api/wifi_reset'">Forget Wi-Fi</button>
</div>
<p class=foot>SoundMind Plant Station &middot; made with care</p>
</section>
</div>

<nav class=tabs><div class=in>
<button class="tab on" data-t=home><span data-i="home:22"></span>Home</button>
<button class=tab data-t=plant><span data-i="sprout:22"></span>Plant</button>
<button class=tab data-t=rules><span data-i="zap:22"></span>Rules</button>
<button class=tab data-t=history><span data-i="chart:22"></span>History</button>
<button class=tab data-t=settings><span data-i="cog:22"></span>Settings</button>
</div></nav>
<div id=toast><span data-i="check:16"></span><span id=toastT></span></div>

<script>
const IC={
leaf:'<path d="M11 20A7 7 0 0 1 9.8 6.1C15.5 5 17 4.48 19 2c1 2 2 4.18 2 8 0 5.5-4.78 10-10 10Z"/><path d="M2 21c0-3 1.85-5.36 5.08-6C9.5 14.52 12 13 13 12"/>',
home:'<path d="M3 10.5 12 3l9 7.5V20a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z"/>',
zap:'<path d="M13 2 3 14h9l-1 8 10-12h-9l1-8z"/>',
chart:'<path d="M3 3v18h18"/><path d="m7 15 4-4 3 3 5-6"/>',
cog:'<path d="M20 7h-9M14 17H5"/><circle cx="17" cy="17" r="3"/><circle cx="7" cy="7" r="3"/>',
temp:'<path d="M14 4v10.54a4 4 0 1 1-4 0V4a2 2 0 0 1 4 0Z"/>',
drop:'<path d="M12 22a7 7 0 0 0 7-7c0-2-1-3.9-3-5.5s-3.5-4-4-6.5c-.5 2.5-2 4.9-4 6.5S5 13 5 15a7 7 0 0 0 7 7z"/>',
hum:'<path d="M7 16.3c2.2 0 4-1.83 4-4.05 0-1.16-.57-2.26-1.71-3.19S7.29 6.75 7 5.3c-.29 1.45-1.14 2.84-2.29 3.76S3 11.1 3 12.25c0 2.22 1.8 4.05 4 4.05z"/><path d="M12.56 6.6A10.97 10.97 0 0 0 14 3.02c.5 2.5 2 4.9 4 6.5s3 3.5 3 5.5a6.98 6.98 0 0 1-11.91 4.97"/>',
sun:'<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M6.34 17.66l-1.41 1.41M19.07 4.93l-1.41 1.41"/>',
rain:'<path d="M4 14.9A7 7 0 1 1 15.7 8h1.8a4.5 4.5 0 0 1 2.5 8.2"/><path d="M16 14v6M8 14v6M12 16v6"/>',
fog:'<path d="M4 14.9A7 7 0 1 1 15.7 8h1.8a4.5 4.5 0 0 1 2.5 8.2"/><path d="M16 17H7M17 21H9"/>',
bulb:'<path d="M9 18h6M10 22h4M15.09 14c.18-.98.65-1.74 1.41-2.5A4.65 4.65 0 0 0 18 8 6 6 0 0 0 6 8c0 1 .23 2.23 1.5 3.5A4.61 4.61 0 0 1 8.91 14"/>',
wifi:'<path d="M5 12.55a11 11 0 0 1 14.08 0M1.42 9a16 16 0 0 1 21.16 0M8.53 16.11a6 6 0 0 1 6.95 0M12 20h.01"/>',
shield:'<path d="M12 22s8-4 8-10V5l-8-3-8 3v7c0 6 8 10 8 10z"/>',
alert:'<path d="M10.29 3.86 1.82 18a2 2 0 0 0 1.71 3h16.94a2 2 0 0 0 1.71-3L13.71 3.86a2 2 0 0 0-3.42 0z"/><path d="M12 9v4M12 17h.01"/>',
check:'<path d="M20 6 9 17l-5-5"/>',
phone:'<rect x="5" y="2" width="14" height="20" rx="2"/><path d="M12 18h.01"/>',
restart:'<path d="M21 12a9 9 0 1 1-3-6.7L21 8"/><path d="M21 3v5h-5"/>',
upload:'<path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4M17 8l-5-5-5 5M12 3v12"/>',
chip:'<rect x="5" y="5" width="14" height="14" rx="2"/><path d="M9 1v4M15 1v4M9 19v4M15 19v4M1 9h4M1 15h4M19 9h4M19 15h4"/>',
link:'<path d="M10 13a5 5 0 0 0 7.54.54l3-3a5 5 0 0 0-7.07-7.07l-1.72 1.71"/><path d="M14 11a5 5 0 0 0-7.54-.54l-3 3a5 5 0 0 0 7.07 7.07l1.71-1.71"/>',
target:'<circle cx="12" cy="12" r="10"/><circle cx="12" cy="12" r="6"/><circle cx="12" cy="12" r="2"/>',
x:'<path d="M18 6 6 18M6 6l12 12"/>',
sprout:'<path d="M7 20h10"/><path d="M10 20c5.5-2.5.8-6.4 3-10"/><path d="M9.5 9.4c1.1.8 1.8 2.2 2.3 3.7-2 .4-3.5.4-4.8-.3-1.2-.6-2.3-1.9-3-4.2 2.8-.5 4.4 0 5.5.8z"/><path d="M14.1 6a7 7 0 0 0-1.1 4c1.9-.1 3.3-.6 4.3-1.4 1-1 1.6-2.3 1.7-4.6-2.7.1-4 1-4.9 2z"/>',
trees:'<path d="M10 10v.2A3 3 0 0 1 8.9 16H5a3 3 0 0 1-1-5.8V10a3 3 0 0 1 6 0Z"/><path d="M7 16v6M13 19v3"/><path d="M12 19h8.3a1 1 0 0 0 .7-1.7L18 14h.3a1 1 0 0 0 .7-1.7L16 9h.2a1 1 0 0 0 .8-1.7L13 3l-1.4 1.5"/>',
seed:'<path d="M10.17 6.6C9.95 7.48 9.64 8.36 9 9s-1.52.95-2.4 1.17A6 6 0 0 0 8 22c7.73 0 14-6.27 14-14a6 6 0 0 0-11.83-1.4Z"/><path d="M5.34 10.62a4 4 0 1 0 5.28-5.28"/>',
cal:'<rect x="3" y="4" width="18" height="18" rx="2"/><path d="M16 2v4M8 2v4M3 10h18"/>'};
const $=s=>document.querySelector(s),$$=s=>document.querySelectorAll(s);
function ic(n,s){s=s||20;return '<svg width="'+s+'" height="'+s+'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">'+IC[n]+'</svg>'}
function icons(r){(r||document).querySelectorAll('[data-i]').forEach(e=>{const p=e.dataset.i.split(':');e.innerHTML=ic(p[0],+p[1]||20);e.removeAttribute('data-i')})}
let D=null,S=null,H=null,R=null,fails=0,range=288,tab='home',busy=false;

/* ---------- helpers ---------- */
const esc=s=>String(s==null?'':s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const hr=h=>{h=h%24;return h==0?'12 AM':h<12?h+' AM':h==12?'12 PM':(h-12)+' PM'};
const ago=s=>s<45?'just now':s<3600?Math.round(s/60)+' min ago':s<86400?(Math.round(s/360)/10)+' h ago':Math.round(s/86400)+' d ago';
const sig=r=>r>-55?'Excellent':r>-67?'Good':r>-75?'Fair':'Weak';
const tAt=(ms,m)=>new Date(ms).toLocaleTimeString([],m?{hour:'numeric',minute:'2-digit'}:{hour:'numeric'});
function upt(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);return d?d+' d '+h+' h':h?h+' h '+m+' min':m+' min'}
function toast(m,bad){$('#toastT').textContent=m;const t=$('#toast');t.querySelector('svg').innerHTML=IC[bad?'x':'check'];t.classList.add('show');clearTimeout(t._h);t._h=setTimeout(()=>t.classList.remove('show'),2000)}
async function api(p){const r=await fetch(p,{cache:'no-store'});if(!r.ok)throw r.status;return r.json()}
function live(ok){const l=$('#live');l.classList.toggle('off',!ok);l.lastChild.textContent=ok?'Live':'Offline'}

/* ---------- data ---------- */
async function poll(){if(busy)return;busy=true;try{D=await api('/api/data');fails=0;live(true);render()}catch(e){if(++fails>1)live(false)}busy=false;if(!R&&D)loadRecipes()}
async function ctl(q,msg){try{S=await api('/api/control?'+q);fill();if(msg)toast(msg);await poll()}catch(e){toast("Couldn't reach the plant station",1)}}
async function loadRecipes(){try{R=await api('/api/recipes');renderPlant()}catch(e){}}
const lsGet=k=>{try{return localStorage.getItem(k)}catch(e){return null}},lsSet=(k,v)=>{try{localStorage.setItem(k,v)}catch(e){}};
function cal(v,msg){ctl('cal='+v,msg)}
function makeAuto(){ctl('mist=auto&led=auto','Mist and light are automatic')}
async function changePw(){const o=$('#pwOld').value,n=$('#pwNew').value,n2=$('#pwNew2').value,e=$('#pwErr');
 const err=m=>{e.textContent=m;e.hidden=!m};
 if(!o)return err('Enter the current password');if(n.length<8||n.length>32)return err('Use 8 to 32 characters');
 if(n!=n2)return err('The new passwords are different');err('');
 try{const r=await fetch('/api/password',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({old:o,new:n})});
  const j=await r.json();if(!r.ok)return err(j.error||'Not changed');
  ['#pwOld','#pwNew','#pwNew2'].forEach(s=>$(s).value='');toast('Password changed');poll()}catch(x){err("Couldn't reach the plant station")}}
['#pwOld','#pwNew','#pwNew2'].forEach(s=>$(s).addEventListener('input',()=>{$('#pwErr').hidden=true}));
function saveBroker(){const v=$('#mqttIn').value.trim();if(v.length<7){toast('Enter the broker address',1);return}ctl('mqtt_host='+encodeURIComponent(v),'Broker saved')}

/* ---------- home ---------- */
const TONE={Comfy:'ok',Hot:'warn',Cold:'warn','Dry air':'warn',Humid:'info',Bright:'sun',Dim:'mute',Dark:'mute',Dry:'mute',Drizzle:'info',Raining:'info',Thirsty:'bad',Happy:'ok',Soaked:'info'};
function tile(i,label,val,unit,st){const t=TONE[st]||'mute';return '<div class=tile><div class=tt><div class="ico t-'+t+'">'+ic(i,18)+'</div><span class="pill t-'+t+'">'+st+'</span></div><div class=lbl>'+label+'</div><div class=val>'+val+'<small>'+unit+'</small></div></div>'}
function mistNote(){const b=D.mist_block;
 if(D.cool_paused&&D.health=='Too hot')return "Mist can't cool this room, so it's paused for "+D.cool_paused_min+' min. A fan or a cooler spot will help.';
 return D.mist?'The mist is running now.':b=='night'?'Mist is paused for the night.':b=='limit'?"Today's mist limit is used up.":b=='recipe'?'This recipe never mists.':b=='off'?'Turn on the mist rule to help.':D.cooling?'Cooling mist runs in short pulses.':'The mist will help.'}
function detail(){const p=D.recipe_name+(D.stage_count>1?' · '+D.stage:'');switch(D.health){
 case 'Needs water':return 'Soil moisture is '+D.soil_moisture+'%, under '+D.t_soil[0]+'% for '+p+'. Time for a drink.';
 case 'Too hot':return "It's "+D.temp_c+'°C, above '+D.t_temp[1]+'°C for '+p+'. '+mistNote();
 case 'Too cold':return "It's "+D.temp_c+'°C, under '+D.t_temp[0]+'°C for '+p+'. Move it somewhere a little warmer.';
 case 'Air too dry':return 'Air humidity is '+D.humidity+'%, under '+D.t_hum[0]+'% for '+p+'. '+mistNote();
 default:return 'Soil, air and temperature are all in range for '+p+'.'}}
const lightHrs=()=>{const lh=D.t_light,st=S?S.led_start:6;return lh<=0?'Off this stage':lh>=24?'All day':hr(st)+'–'+((st+lh)%24==0?'midnight':hr(st+lh))};
function render(){
 const s=D.soil_moisture,l=D.health_level;
 $('#hero').className='card hero l'+l;$('#headline').textContent=D.health;$('#detail').textContent=detail();
 $('#soilv').textContent=s+'%';const rp=$('#ringp');rp.style.strokeDashoffset=307.9*(1-s/100);
 rp.style.stroke='var(--'+(TONE[D.soil_status]=='bad'?'bad':TONE[D.soil_status]=='info'?'info':'ok')+')';
 $('#calhint').hidden=!(S&&S.soil_dry==4095&&S.soil_wet==0);
 const m=$('#qMist');m.classList.toggle('on',D.mist);
 $('#qMistT').textContent=D.mist?'Stop mist':'Mist now';
 $('#qMistS').textContent=D.mist?'Spraying · '+D.mist_left_s+' s left':(S?S.mist_on_s:20)+' s burst';
 const g=$('#qLight');g.classList.toggle('on',D.led);
 $('#qLightS').textContent=D.led?(D.led_mode=='on'?'On · tap for auto':'On · automatic'):(D.led_mode=='off'?'Off · rule paused':'Off · automatic');
 $('#tiles').innerHTML=
  tile('temp','Temperature',D.temp_c==null?'--':D.temp_c.toFixed(1),'°C',D.temp_status)+
  tile('hum','Air humidity',D.humidity==null?'--':D.humidity,'%',D.humidity_status)+
  tile('sun','Sunlight',D.light,'%',D.light_status)+
  tile('rain','Rain',D.rain_pct,'%',D.rain_status);
 $('#pwhint').hidden=!D.pass_default;
 const sec=location.protocol=='https:',hu='https://'+(D.ip||location.hostname)+'/';
 $('#httpsCard').hidden=!D.https;
 if(D.https){const hc=$('#httpsChip');hc.className='pill t-'+(sec?'ok':'warn');hc.textContent=sec?'You are on it':'Not in use';
  $('#httpsUrl').textContent='https://plantstation.local/  ·  '+hu;$('#httpsGo').href=hu;$('#httpsGo').hidden=sec}
 const pc=$('#pwChip');pc.className='pill t-'+(D.pass_default?'warn':'ok');pc.textContent=D.pass_default?'Default':'Your own';
 /* recipe needs automatic outputs */
 const man=D.manual||'',mm=man.includes('mist'),ml=man.includes('light');
 const aT=mm&&ml?'Mist and grow light are not automatic':mm?(D.mist_mode=='off'?'Mist is switched off':'Mist is on by hand'):(D.led_mode=='off'?'Grow light is switched off':'Grow light is on by hand');
 const aS=D.recipe_name+(mm&&ml?" can't keep its targets.":mm?" can't cool the plant or raise humidity.":" can't control the light hours.")+' Make it automatic again.';
 [['#autohint','#autoT','#autoS'],['#pAuto','#pAutoT','#pAutoS']].forEach(([c,t,s])=>{$(c).hidden=!man;if(man){$(t).textContent=aT;$(s).textContent=aS}});
 const ev=$('#evhint'),evOk=D.event&&D.event_age_s>=0&&D.event_age_s<172800&&lsGet('evseen')!=D.event;
 ev.hidden=!evOk;if(evOk)$('#evT').textContent=D.event;
 if(S){
  let ms;const b=D.mist_block;
  if(D.mist)ms=(D.mist_why=='cool'?'Cooling pulse':D.mist_why=='humidity'?'Raising humidity':'Spraying')+' · '+D.mist_left_s+' s left';
  else if(b=='off')ms='Automatic mist is off';
  else if(b=='recipe')ms='Off for the '+esc(D.recipe_name)+' recipe';
  else if(b=='night')ms='Paused for the night';
  else if(b=='limit')ms="Today's limit of "+S.mist_day_m+' min is used';
  else if(D.cool_paused)ms="Can't cool this room · cooling paused "+D.cool_paused_min+' min (try a fan or a cooler spot)';
  else if(D.cooling)ms='Cooling · next pulse in '+D.cool_wait_s+' s';
  else if(D.mist_rest_s>0)ms='Resting · checks again in '+(D.mist_rest_s<60?D.mist_rest_s+' s':Math.ceil(D.mist_rest_s/60)+' min');
  else ms='Cools above '+D.t_temp[1]+'°C · sprays below '+D.t_hum[0]+'% humidity';
  const mt=Math.round(D.mist_today_s/60);
  let ls=D.led?(D.led_mode=='on'?'On · switched on by you':'On · sunlight is low'):(S.led=='off'?'Grow light rule is off':D.t_light<=0?'Stays off in this stage':'Turns on below '+S.led_light+'% sunlight');
  const sc=D.score<0?'Learning':D.score+'% in range';
  $('#activity').innerHTML=
   '<div class=row><div class="ico t-ok">'+ic('sprout',19)+'</div><div class=tx><b>'+esc(D.recipe_name+(D.stage_count>1?' · '+D.stage:''))+'</b><span>'+(D.day?'Day '+D.day:'Waiting for the clock')+' · '+sc+'</span></div><div class=rt>'+waterTxt()+'</div></div>'+
   '<div class=row><div class="ico t-info">'+ic('fog',19)+'</div><div class=tx><b>Mist</b><span>'+ms+'</span></div><div class=rt>Today<br>'+(D.mist_today_s<60?D.mist_today_s+' s':mt+' min')+'</div></div>'+
   '<div class=row><div class="ico t-vio">'+ic('bulb',19)+'</div><div class=tx><b>Grow light</b><span>'+ls+'</span></div><div class=rt>'+lightHrs()+'</div></div>'+
   '<div class=row><div class="ico t-'+(D.mqtt?'ok':'mute')+'">'+ic('chip',19)+'</div><div class=tx><b>Home Assistant</b><span>'+(D.mqtt?'Connected and sharing readings':'Not connected')+'</span></div></div>';}
 $('#foot').textContent='Updated '+tAt(Date.now(),1)+' · Wi-Fi '+sig(D.rssi).toLowerCase();
 /* settings live values */
 $('#calSoilPct').textContent=s+'%';$('#calSoilRaw').textContent='reading '+D.soil_raw;
 $('#calRainPct').textContent=D.rain_pct+'%';$('#calRainRaw').textContent='reading '+D.rain_raw;
 const n=D.rssi>-55?4:D.rssi>-65?3:D.rssi>-75?2:1;
 $('#wifiV').innerHTML='<span class=bars>'+[5,8,11,14].map((h,i)=>'<i class="'+(i<n?'f':'')+'" style="height:'+h+'px"></i>').join('')+'</span>'+sig(D.rssi)+' · '+D.rssi+' dBm';
 $('#ipV').textContent=D.ip;
 const mu='http://'+(D.ip||'plantstation.local')+'/mcp';
 if($('#mcpUrl').textContent!=mu)$('#mcpUrl').textContent=mu;
 const mc=$('#mqttChip');mc.className='pill t-'+(D.mqtt?'ok':'bad');mc.textContent=D.mqtt?'Connected':'Offline';
 $('#fwV').textContent='v'+D.version;$('#upV').textContent=upt(D.uptime_s);$('#idV').textContent=D.id;
 /* rules live values */
 $('#rTHi').textContent=D.t_temp[1]+' °C';$('#rHLo').textContent=D.t_hum[0]+'%';$('#rHHi').textContent=D.t_hum[1]+'%';
 $('#rLH').textContent=D.t_light+' h';$('#rLTo').textContent=D.t_light>0&&D.t_light<24?'(until '+lightHrs().split('–')[1]+')':'';
 $('#rMistNote').textContent=(D.mist_block=='recipe'?'The '+D.recipe_name+' recipe keeps the mist off. ':'')+'Limits come from your recipe ('+D.recipe_name+(D.stage_count>1?' · '+D.stage:'')+') on the Plant tab. Mist started by hand always stops after 10 minutes.';
 renderPlant();
}
function waterTxt(){const w=D.water_in_h;return w==0?'Water<br>now':w>0?'Water in<br>'+(w<48?w+' h':Math.round(w/24)+' days'):w==-2?'Water<br>not soon':''}

/* ---------- plant ---------- */
function renderPlant(){if(!D||!R)return;const r=R.find(x=>x.id==D.recipe)||R[0],st=r.stages,n=st.length,i=D.stage_idx;
 let tl='';
 if(n>1){const known=st.filter(s=>s.days).map(s=>s.days),avg=known.length?known.reduce((a,b)=>a+b)/known.length:7;
  const w=st.map(s=>s.days||avg);
  tl='<div class=tl>'+st.map((s,j)=>{const f=j<i?'done':'';let fill='';
   if(j==i)fill='<i style="width:'+(s.days&&D.stage_day?Math.min(100,(D.stage_day-1)/s.days*100+3):100).toFixed(0)+'%"></i>';
   return '<div class="'+f+'" style="flex:'+w[j]+'">'+fill+'</div>'}).join('')+'</div>'+
   '<div class=tln>'+st.map((s,j)=>'<span class="'+(j==i?'on':'')+'" style="flex:'+w[j]+'">'+esc(s.name)+'</span>').join('')+'</div>'}
 const cur=st[Math.min(i,n-1)];
 let note;
 if(!D.clock)note='Waiting for the internet clock to start counting days.';
 else if(D.ramp<100)note='Soil, air and temperature ease into '+esc(cur.name)+' targets over 2 days · '+D.ramp+'% there. Light changed straight away.';
 else if(i+1<n&&cur.days)note=esc(st[i+1].name)+' starts in about '+Math.max(0,cur.days-D.stage_day+1)+' days.';
 else if(i+1<n)note='Tap '+(i==0?'"I see sprouts"':'"Next stage"')+' when it is ready for '+esc(st[i+1].name)+'.';
 else note=n>1?'Final stage. Harvest and enjoy.':esc(r.desc);
 const sprout=i==0&&/Germ|Blackout/.test(cur.name);
 $('#pHero').innerHTML='<div class=rule-h><div class="ico t-ok">'+ic(IC[r.icon]?r.icon:'leaf',22)+'</div><div class=tx><b style="font-size:17px">'+esc(r.name)+'</b><span>'+
  (n==1?'One stage · same targets every day':esc(cur.name)+(cur.days&&D.stage_day?' · day '+D.stage_day+' of '+cur.days:''))+'</span></div>'+(D.day?'<span class="pill t-ok">'+ic('cal',13)+'Day '+D.day+'</span>':'')+'</div>'+
  tl+'<div class=pnote>'+note+'</div><div class=btns>'+
  (i+1<n?'<button class="btn solid" id=pNext>'+(sprout?ic('sprout',16)+'I see sprouts':'Next stage')+'</button>':'<button class="btn ghost" id=pPrev'+(i?'':' hidden')+'>Previous stage</button>')+
  '<button class="btn ghost" id=pPlant>'+ic('cal',16)+'Planted today</button></div>'+
  (i>0&&i+1<n?'<div style="text-align:center;margin-top:8px"><button class="btn sm ghost" id=pPrev>Previous stage</button></div>':'');
 const nx=$('#pNext'),pv=$('#pPrev');
 if(nx)nx.onclick=()=>ctl('stage_next=1','Moved to '+st[i+1].name).then(loadRecipes);
 if(pv)pv.onclick=()=>confirm('Go back to '+st[Math.max(0,i-1)].name+'?')&&ctl('stage_prev=1','Back to '+st[Math.max(0,i-1)].name);
 $('#pPlant').onclick=()=>confirm('Start '+r.name+' from day 1 today? Mist and grow light go to automatic.')&&ctl('planted=1','Day 1 starts today · all automatic');
 /* stats */
 const w=D.water_in_h,sc=D.score;
 $('#pStats').innerHTML='<div class=tile><div class=tt><div class="ico t-ok">'+ic('leaf',18)+'</div></div><div class=lbl>In range, last 24 h</div><div class=val>'+(sc<0?'--':sc)+'<small>'+(sc<0?'learning':'%')+'</small></div></div>'+
  '<div class=tile><div class=tt><div class="ico t-'+(w==0?'bad':'info')+'">'+ic('drop',18)+'</div></div><div class=lbl>Water</div><div class=val>'+
  (w==0?'Now':w>0?(w<48?w+'<small>h</small>':Math.round(w/24)+'<small>days</small>'):w==-2?'<small style="margin:0">Not soon</small>':'<small style="margin:0">Learning</small>')+'</div></div>';
 /* targets */
 const bar=(lo,hi,a,b,v)=>{const x=q=>Math.max(0,Math.min(100,(q-a)/(b-a)*100));const ok=v!=null&&v>=lo&&v<=hi;
  return '<div class=tbar><div class=bd style="left:'+x(lo)+'%;width:'+Math.max(2,x(hi)-x(lo))+'%"></div>'+(v==null?'':'<div class=dt style="left:'+x(v)+'%;background:var(--'+(ok?'ok':'warn')+')"></div>')+'</div>'};
 const row=(name,unit,v,t,a,b)=>'<div class=trow><div class=trh><b>'+name+'</b><span>'+t[0]+'–'+t[1]+unit+' · now '+(v==null?'--':v+unit)+'</span></div>'+bar(t[0],t[1],a,b,v)+'</div>';
 const lh=D.t_light,ls=S?S.led_start:6;
 let lb='<div class=tbar>';
 if(lh>0){const s=ls/24*100,e=(ls+lh)/24*100;lb+='<div class=bd style="left:'+s+'%;width:'+Math.min(100-s,e-s)+'%"></div>'+(e>100?'<div class=bd style="left:0;width:'+(e-100)+'%"></div>':'')}
 lb+='</div>';
 $('#pTargets').innerHTML=row('Soil moisture','%',D.soil_moisture,D.t_soil,0,100)+row('Air humidity','%',D.humidity,D.t_hum,0,100)+
  row('Temperature',' °C',D.temp_c,D.t_temp,0,45)+
  '<div class=trow><div class=trh><b>Grow light</b><span>'+(lh>0?lh+' h a day · '+lightHrs():'Off in this stage')+'</span></div>'+lb+'</div>';
 /* recipe list */
 $('#pList').innerHTML=R.map(x=>'<button class="rc'+(x.id==D.recipe?' on':'')+'" data-r="'+esc(x.id)+'"><div class="ico t-'+(x.id==D.recipe?'ok':'mute')+'">'+ic(IC[x.icon]?x.icon:'leaf',19)+'</div><div><b>'+esc(x.name)+'</b><span>'+esc(x.desc)+'</span><span>'+
  (x.kind=='user'?'<span class=mine>Yours</span> · ':'')+(x.stages.length>1?x.stages.length+' stages':'1 stage')+(x.mist?'':' · no mist')+'</span>'+
  (x.kind=='user'&&x.id!=D.recipe?'<span class=rdel data-del="'+esc(x.id)+'">Delete</span>':'')+'</div></button>').join('');
 const cu=R.find(x=>x.id=='custom'),c=$('#pCustom');c.hidden=D.recipe!='custom';
 if(cu){const s=cu.stages[0],m={c_soil_lo:s.soil[0],c_soil_hi:s.soil[1],c_hum_lo:s.hum[0],c_hum_hi:s.hum[1],c_temp_lo:s.temp[0],c_temp_hi:s.temp[1],c_light:s.light};
  c.querySelectorAll('[data-c]').forEach(el=>{if(el!==document.activeElement)el.value=m[el.dataset.c]})}
}
$('#pList').addEventListener('click',async e=>{const del=e.target.closest('[data-del]');
 if(del){e.stopPropagation();const id=del.dataset.del;if(!confirm('Delete the recipe "'+id+'"?'))return;
  try{const r=await fetch('/api/recipe_delete?id='+encodeURIComponent(id));const j=await r.json();if(!r.ok)throw j.error;R=j;renderPlant();toast('Recipe deleted')}catch(x){toast(typeof x=='string'?x:"Couldn't delete",1)}return}
 const b=e.target.closest('[data-r]');if(!b||!R)return;const id=b.dataset.r,x=R.find(r=>r.id==id);
 if(id==D.recipe){if(id=='custom')$('#pCustom').scrollIntoView({behavior:'smooth'});return}
 if(confirm('Switch to '+x.name+'? Day 1 starts today, and mist and grow light go to automatic.'))ctl('recipe='+id,x.name+' recipe on · all automatic').then(loadRecipes)});
$('#evX').addEventListener('click',()=>{if(D)lsSet('evseen',D.event);$('#evhint').hidden=true});

/* ---------- rules ---------- */
const SW=[['grow','Grow (red + blue)','conic-gradient(#ff3d3d 0 25%,#3d6bff 0 50%,#ff3d3d 0 75%,#3d6bff 0)'],['#ffb066','Warm'],['#fff1d0','Daylight'],['#9fd0ff','Cool'],['#b06bff','Violet'],['#3dff8a','Green']];
function buildRules(){
 $('#sws').innerHTML=SW.map(w=>'<button class=swb data-c="'+w[0]+'" title="'+w[1]+'" style="background:'+(w[2]||w[0])+'"></button>').join('')+
  '<label class=swb id=swCustom title="Pick any colour" style="background:conic-gradient(#f44,#fd3,#4e6,#3cf,#76f,#f4c,#f44)"><input type=color id=colIn aria-label="Custom colour"></label>';
 const hrs=Array.from({length:24},(_,h)=>'<option value='+h+'>'+hr(h)+'</option>').join('');
 $('#selFrom').innerHTML=hrs;$('#selNF').innerHTML=hrs;$('#selNT').innerHTML=hrs;
 $('#sws').addEventListener('click',e=>{const b=e.target.closest('[data-c]');if(!b)return;const c=b.dataset.c;
  if(c=='grow')ctl('led_effect=grow','Grow colours on');else ctl('led_effect=solid&led_color='+encodeURIComponent(c),'Colour saved')});
 $('#colIn').addEventListener('change',e=>ctl('led_effect=solid&led_color='+encodeURIComponent(e.target.value),'Colour saved'));
 $('[data-k=led_bright]').addEventListener('input',strip);
}
function strip(){if(!S)return;const b=+$('[data-k=led_bright]').value,grow=S.led_effect=='grow';
 $('#brightv').textContent=Math.round(b/255*100)+'%';
 $('#strip').innerHTML=Array.from({length:12},(_,i)=>{const c=grow?(i%2?'#4d6bff':'#ff3d3d'):S.led_color;
  return '<i style="background:'+c+';opacity:'+(.3+.7*b/255).toFixed(2)+';box-shadow:0 0 '+Math.round(3+12*b/255)+'px '+c+'"></i>'}).join('')}
function fill(){if(!S)return;
 $$('[data-k]').forEach(el=>{if(el===document.activeElement)return;const v=S[el.dataset.k];if(v===undefined)return;if(el.type=='checkbox')el.checked=!!v;else el.value=v});
 $('[data-sw=mist]').checked=S.mist!='off';$('[data-sw=led]').checked=S.led!='off';
 $('#rMist').classList.toggle('dim',S.mist=='off');$('#rLight').classList.toggle('dim',S.led=='off');
 $('#mistManual').hidden=S.mist!='on';$('#lightManual').hidden=S.led!='on';
 const sel=S.led_effect=='grow'?'grow':S.led_color.toLowerCase(),known=SW.find(w=>w[0]==sel);
 $$('#sws .swb').forEach(b=>b.classList.toggle('on',b.dataset.c==sel||(b.id=='swCustom'&&!known)));
 $('#swName').textContent=known?known[1]:'Custom '+S.led_color;$('#colIn').value=S.led_color;
 strip();
 if(document.activeElement!==$('#mqttIn'))$('#mqttIn').value=S.mqtt_host;
 const c1=$('#calSoilChip'),sc=!(S.soil_dry==4095&&S.soil_wet==0);c1.className='pill t-'+(sc?'ok':'warn');c1.textContent=sc?'Calibrated':'Not calibrated';
 const c2=$('#calRainChip'),rc=!(S.rain_dry==4095&&S.rain_wet==0);c2.className='pill t-'+(rc?'ok':'warn');c2.textContent=rc?'Calibrated':'Not calibrated';
}
document.addEventListener('change',e=>{const el=e.target;
 if(el.dataset.c){const v=parseInt(el.value);if(isNaN(v)||v<+el.min||v>+el.max){toast('Use '+el.min+' to '+el.max,1);renderPlant();return}
  ctl(el.dataset.c+'='+v,'Custom recipe saved').then(loadRecipes);return}
 if(el.dataset.sw){const on=el.checked,k=el.dataset.sw,n=D?D.recipe_name:'The recipe';
  ctl(k+'='+(on?'auto':'off'),on?(k=='mist'?'Mist':'Grow light')+' is automatic':(k=='mist'?'Mist off: '+n+" can't spray":'Light off: '+n+" can't add light"));return}
 const k=el.dataset.k;if(!k)return;
 if(el.type=='number'){const v=parseFloat(el.value);if(isNaN(v)||v<+el.min||v>+el.max){toast('Use '+el.min+' to '+el.max,1);fill();return}}
 const v=el.type=='checkbox'?(el.checked?1:0):el.value;ctl(k+'='+encodeURIComponent(v),'Saved')});

/* ---------- history ---------- */
async function loadHist(){try{H=await api('/api/history');drawHist()}catch(e){}}
function drawHist(){if(!H)return;const rows=H.rows.slice(-range),n=rows.length;
 $('#histEmpty').hidden=n>=2;$('#charts').hidden=n<2;
 $('#histSub').textContent=n?'Showing '+n+' readings, one every 5 minutes. Touch a graph to look back.':'A reading is saved every 5 minutes.';
 if(n<2)return;
 const step=H.interval_s*1000,end=Date.now()-H.age_s*1000,T=i=>end-(n-1-i)*step;
 const on=k=>S&&S[k]!='off',tg=k=>D&&D[k]?D[k]:null;
 const defs=[
  {k:'t',name:'Temperature',unit:'°C',dec:1,c:'warn',v:rows.map(r=>r[5]&4?r[0]/10:null),band:tg('t_temp')},
  {k:'h',name:'Air humidity',unit:'%',dec:0,c:'info',min:0,max:100,v:rows.map(r=>r[5]&8?r[1]:null),band:tg('t_hum')},
  {k:'l',name:'Sunlight',unit:'%',dec:0,c:'sun',min:0,max:100,v:rows.map(r=>r[2]),thr:on('led')?S.led_light:null,tl:'Light on'},
  {k:'s',name:'Soil moisture',unit:'%',dec:0,c:'ok',min:0,max:100,v:rows.map(r=>r[3]),band:tg('t_soil')}];
 let h='';
 defs.forEach(d=>{const vv=d.v.filter(x=>x!=null);if(!vv.length)return;d.lo=Math.min(...vv);d.hi=Math.max(...vv);d.cur=vv[vv.length-1];
  d.sub='Low '+d.lo.toFixed(d.dec)+d.unit+' · High '+d.hi.toFixed(d.dec)+d.unit;
  h+='<div class=card><div class=ch-h><div><b>'+d.name+'</b><div class=ch-s id=cs_'+d.k+'>'+d.sub+'</div></div><div class=ch-v id=cv_'+d.k+'>'+d.cur.toFixed(d.dec)+'<small>'+d.unit+'</small></div></div>'+chart(d,n,T)+'</div>'});
 const mi=rows.map(r=>r[5]&1),li=rows.map(r=>r[5]&2);
 let runs=0;mi.forEach((x,i)=>{if(x&&!(i&&mi[i-1]))runs++});
 const lh=li.filter(Boolean).length*H.interval_s/3600;
 const W=320,bw=W/n,bars=(a,y,c)=>a.map((x,i)=>x?'<rect x="'+(i*bw).toFixed(1)+'" y="'+y+'" width="'+Math.max(bw,1.5).toFixed(1)+'" height="18" style="fill:var(--'+c+')"/>':'').join('');
 h+='<div class=card><div class=ch-h><div><b>Mist and light</b><div class=ch-s>Mist ran '+runs+(runs==1?' time':' times')+' · light on '+(Math.round(lh*10)/10)+' h</div></div></div>'+
  '<div class=legend><span><i style="background:var(--info)"></i>Mist</span><span><i style="background:var(--vio)"></i>Grow light</span></div>'+
  '<svg class=chart viewBox="0 0 320 64"><rect x=0 y=2 width=320 height=18 rx=6 style="fill:var(--card2)"/><rect x=0 y=26 width=320 height=18 rx=6 style="fill:var(--card2)"/>'+
  bars(mi,2,'info')+bars(li,26,'vio')+xlab(n,T,62)+'</svg></div>';
 $('#charts').innerHTML=h;defs.forEach(d=>hook(d,n,T))}
function xlab(n,T,y){const idx=[0,Math.round((n-1)/3),Math.round(2*(n-1)/3),n-1],a=['start','middle','middle','end'],m=Math.abs(T(n-1)-T(0))<3*3600e3;
 return idx.map((i,j)=>'<text x="'+(n<2?0:i*320/(n-1)).toFixed(1)+'" y="'+y+'" text-anchor="'+a[j]+'">'+tAt(T(i),m)+'</text>').join('')}
function chart(d,n,T){const W=320,Ht=134,top=12,bot=22;let lo=d.min,hi=d.max;
 if(lo==null){lo=d.lo;hi=d.hi;if(d.thr!=null){lo=Math.min(lo,d.thr);hi=Math.max(hi,d.thr)}if(d.band){lo=Math.min(lo,d.band[0]);hi=Math.max(hi,d.band[1])}const p=Math.max(1,(hi-lo)*.25);lo=Math.floor(lo-p);hi=Math.ceil(hi+p)}
 const X=i=>i*W/(n-1),Y=v=>top+(Ht-top-bot)*(1-(v-lo)/((hi-lo)||1));d.X=X;d.Y=Y;
 let line='',area='',seg=[];const base=Ht-bot;
 const fl=()=>{if(seg.length){const p=seg.map((q,j)=>(j?'L':'M')+q[0].toFixed(1)+' '+q[1].toFixed(1)).join('');line+=p;
  area+=p+'L'+seg[seg.length-1][0].toFixed(1)+' '+base+'L'+seg[0][0].toFixed(1)+' '+base+'Z'}seg=[]};
 d.v.forEach((v,i)=>{if(v==null)fl();else seg.push([X(i),Y(v)])});fl();
 let g='';
 if(d.band){const y1=Y(Math.min(hi,d.band[1])),y2=Y(Math.max(lo,d.band[0]));g+='<rect x=0 width=320 y='+y1.toFixed(1)+' height='+Math.max(0,y2-y1).toFixed(1)+' rx=4 style="fill:var(--ok);opacity:.1"/><text x=2 y='+(y1+11).toFixed(1)+' style="fill:var(--ok)">Target '+d.band[0]+'–'+d.band[1]+d.unit+'</text>'}
 [lo,(lo+hi)/2,hi].forEach(v=>{const y=Y(v).toFixed(1);g+='<line x1=0 x2=320 y1='+y+' y2='+y+' style="stroke:var(--line)"/><text x=320 y='+(y-3)+' text-anchor=end>'+(Math.round(v*10)/10)+'</text>'});
 if(d.thr!=null&&d.thr>=lo&&d.thr<=hi){const y=Y(d.thr).toFixed(1);g+='<line x1=0 x2=320 y1='+y+' y2='+y+' stroke-dasharray="4 4" style="stroke:var(--'+d.c+');opacity:.7"/><text x=2 y='+(y-4)+' style="fill:var(--'+d.c+')">'+d.tl+' '+d.thr+d.unit+'</text>'}
 let li=-1;d.v.forEach((v,i)=>{if(v!=null)li=i});
 return '<svg class=chart id=sv_'+d.k+' viewBox="0 0 320 '+Ht+'"><defs><linearGradient id=g_'+d.k+' x1=0 y1=0 x2=0 y2=1><stop offset=0 style="stop-color:var(--'+d.c+');stop-opacity:.32"/><stop offset=1 style="stop-color:var(--'+d.c+');stop-opacity:0"/></linearGradient></defs>'+
  g+'<path d="'+area+'" fill="url(#g_'+d.k+')"/><path d="'+line+'" fill=none stroke-width=2.2 stroke-linejoin=round stroke-linecap=round style="stroke:var(--'+d.c+')"/>'+
  (li>=0?'<circle cx='+X(li).toFixed(1)+' cy='+Y(d.v[li]).toFixed(1)+' r=3.5 style="fill:var(--'+d.c+')"/>':'')+
  '<line id=cl_'+d.k+' y1='+top+' y2='+base+' stroke-width=1 style="stroke:var(--sub);opacity:0"/><circle id=cc_'+d.k+' r=5 stroke-width=2.5 style="fill:var(--'+d.c+');stroke:var(--card);opacity:0"/>'+
  xlab(n,T,Ht-6)+'</svg>'}
function hook(d,n,T){const sv=$('#sv_'+d.k);if(!sv)return;const L=$('#cl_'+d.k),C=$('#cc_'+d.k);
 const show=e=>{const r=sv.getBoundingClientRect();let i=Math.round((e.clientX-r.left)/r.width*(n-1));i=Math.max(0,Math.min(n-1,i));
  const v=d.v[i];if(v==null)return;const x=d.X(i);L.setAttribute('x1',x);L.setAttribute('x2',x);C.setAttribute('cx',x);C.setAttribute('cy',d.Y(v));
  L.style.opacity=.45;C.style.opacity=1;$('#cv_'+d.k).innerHTML=v.toFixed(d.dec)+'<small>'+d.unit+'</small>';$('#cs_'+d.k).textContent='at '+tAt(T(i),1)};
 const hide=()=>{L.style.opacity=0;C.style.opacity=0;$('#cv_'+d.k).innerHTML=d.cur.toFixed(d.dec)+'<small>'+d.unit+'</small>';$('#cs_'+d.k).textContent=d.sub};
 sv.addEventListener('pointermove',show);sv.addEventListener('pointerdown',show);sv.addEventListener('pointerleave',hide);sv.addEventListener('pointercancel',hide)}
$('#rangeSeg').addEventListener('click',e=>{const b=e.target.closest('button');if(!b)return;range=+b.dataset.r;$$('#rangeSeg button').forEach(x=>x.classList.toggle('on',x===b));drawHist()});

/* ---------- navigation ---------- */
function go(t){tab=t;$$('.page').forEach(p=>p.hidden=p.id!=t);$$('.tab').forEach(b=>b.classList.toggle('on',b.dataset.t==t));
 history.replaceState(null,'','#'+t);window.scrollTo(0,0);if(t=='history')loadHist();if(t=='plant')loadRecipes();
 if(t=='settings')api('/api/tls').then(j=>{$('#caFp').textContent=j.fingerprint_sha256||'not ready yet'}).catch(()=>{})}
$$('.tab').forEach(b=>b.addEventListener('click',()=>go(b.dataset.t)));
$('#qMist').addEventListener('click',()=>D&&(D.mist?ctl('mist_stop=1','Mist stopped'):ctl('mist_burst=1','Misting for '+(S?S.mist_on_s:20)+' s')));
$('#qLight').addEventListener('click',()=>D&&(D.led_mode=='on'?ctl('led=auto','Grow light back on auto'):ctl('led=on','Grow light on')));
if(matchMedia('(display-mode: standalone)').matches||navigator.standalone){$('#installSec').hidden=true;$('#installCard').hidden=true}

icons();buildRules();
const h0=location.hash.slice(1);if(['plant','rules','history','settings'].includes(h0))go(h0);
ctl('clock='+Math.floor(Date.now()/1000)+','+new Date().getTimezoneOffset());loadRecipes();   /* the phone tells the station the time: no internet needed */setInterval(poll,2000);setInterval(()=>{if(tab=='history')loadHist()},60000);
document.addEventListener('visibilitychange',()=>{if(!document.hidden)poll()});
</script></body></html>)APP";
