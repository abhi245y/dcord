"""Walks the menu in a browser and prints focus and overflow problems. Run from control-center/."""
import os
from playwright.sync_api import sync_playwright
os.makedirs('build/preview',exist_ok=True)
E=os.environ.get('CHROMIUM') # when Playwright's own browser is missing
with sync_playwright() as p:
    b=p.chromium.launch(executable_path=E); pg=b.new_page(viewport=dict(width=1920,height=1080))
    pg.set_default_timeout(4000); errs=[]; pg.on('pageerror',lambda e:errs.append(str(e))); pg.on('console',lambda m:errs.append(m.text) if m.type in('error','warning') else None)
    pg.goto('file://'+os.path.abspath('tests/preview/index.html')); pg.wait_for_timeout(500)
    foc=lambda:pg.evaluate("document.activeElement.dataset.id")
    clip=dict(x=40,y=60,width=1250,height=860)
    def shot(n):
        pg.wait_for_timeout(350); pg.screenshot(path=f'build/preview/{n}.png',clip=clip)
        o=pg.evaluate("""(()=>{const P=document.querySelector('#popup').getBoundingClientRect();let bad=[];document.querySelectorAll('#popup *').forEach(e=>{const r=e.getBoundingClientRect();if(r.bottom>P.bottom+1||r.right>P.right+1||r.top<P.top-1)bad.push((e.dataset.id||e.textContent.slice(0,20)||e.src||e.tagName)+' '+Math.round(r.right-P.right)+','+Math.round(r.bottom-P.bottom))});
          document.querySelectorAll('.t').forEach(e=>{if(e.scrollWidth>e.clientWidth+1)bad.push('CLIP '+e.textContent)});return bad})()""")
        print(n,'focus',foc(),'overflow',o[:6])
    press=lambda k:(pg.keyboard.press(k),pg.wait_for_timeout(60))
    go=lambda i:(pg.focus(f'[data-id=dcord-{i}]'),press('Enter'),pg.wait_for_timeout(300))
    shot('home')
    go('voice'); shot('voice'); pg.focus('[data-id=dcord-nova]'); press('ArrowRight'); press('ArrowRight'); go('rin'); shot('voice2')
    go('chat'); shot('chat'); go('reply0'); shot('chat2'); pg.fill('[data-id=dcord-compose]','typed msg'); press('Enter'); shot('chat3')
    pg.focus('[data-id=dcord-reply1]');press('Escape'); print('back->',foc()); pg.wait_for_timeout(300); press('Escape'); pg.wait_for_timeout(300); print('home?',foc())
    go('live'); shot('live'); go('broadcast'); shot('homelive'); go('rooms'); shot('rooms')
    def chk(n,*ok):
        pg.wait_for_timeout(350); f=foc(); print('FOCUS',n,f,'OK' if f in ['dcord-'+x for x in ok] else 'BAD')
    press('s'); chk('square to other','room-lantern'); press('s'); chk('square to live','room-squad')
    go('room-ember'); shot('switch'); chk('switch','cancel'); press('Escape'); chk('switch back','room-ember')
    go('room-ember'); go('switch'); shot('ember'); chk('joined','mic'); press('Escape'); chk('joined back','voice')
    go('rooms'); go('room-pier'); go('switch'); shot('alone'); press('Escape'); go('settings'); shot('settings')
    for x in ('voice','overlay','alerts'): go('set-'+x); shot('set-'+x); press('Escape'); chk('back '+x,'set-'+x)
    go('set-voice'); go('input'); print('PICKER',pg.evaluate('document.activeElement.innerText')); go('X') if 0 else None; pg.focus('[data-id=opt2]'); press('Enter'); chk('picked','input'); print('VALUE',pg.inner_text('[data-id=dcord-input]')); press('Escape')
    press('Escape')
    go('voice'); go('leave'); shot('leave'); go('exit'); shot('left'); chk('left','rooms')
    go('chat'); shot('chatoff'); go('rooms'); chk('rooms off','room-squad'); go('room-squad'); chk('rejoin','mic'); press('Escape'); chk('rejoin back','voice')
    print('\n'.join(pg.evaluate('logs')[:4])); print('ERRORS',errs[:8]); b.close()
