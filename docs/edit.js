/* The site's edit mode (index.html?edit): texts editable in place, bullets and screenshots added, moved, deleted,
 * SAVE downloads the edited index.html. Nothing here reaches the published page: SAVE strips it again. */
(() => {
  const IMGS = ['splash', 'tape', 'tape-tools', 'scene-remix', 'quantization', 'tempo', 'projects', 'preset',
    'combination', 'adjust-knit', 'adjust-rayon', 'adjust-jacquard', 'adjust-bellows', 'adjust-cane', 'adjust-voile',
    'adjust-oriental', 'drumkit', 'drumkit-adjust', 'polyphony', 'scale', 'chords', 'arpeggiator', 'sample-recorder',
    'sample-kit', 'sample-parameters', 'kit-amplitude', 'amplitude', 'filter', 'fx-sends', 'character', 'fx1', 'fx2',
    'background-noise', 'master-lfo', 'master-eq', 'master-out', 'mix', 'tuning', 'system', 'pitch-bend'];
  const css = document.createElement('style');
  css.id = 'ed-css';
  css.textContent = `
    #ed-bar { position: fixed; top: 0; left: 0; right: 0; z-index: 50; display: flex; gap: 8px; align-items: center;
      padding: 6px 10px; background: #a01e32; color: #fff; font: 14px system-ui, sans-serif; }
    #ed-bar b { margin-right: auto; }
    #ed-bar button, #ed-pick button { font: 14px system-ui, sans-serif; padding: 4px 10px; border-radius: 6px;
      border: 0; cursor: pointer; background: #fff; color: #2b211b; }
    [contenteditable] { outline: 1px dashed #8c7a6688; outline-offset: 2px; cursor: text; }
    [contenteditable]:focus { outline: 2px solid #ff7000; }
    .ed-x { position: absolute; top: -8px; right: -8px; width: 22px; height: 22px; border-radius: 50%; border: 0;
      background: #a01e32; color: #fff; font: bold 14px/22px system-ui; cursor: pointer; z-index: 5; display: none; }
    .shots figure, ul li { position: relative; }
    .shots figure:hover > .ed-x, ul li:hover > .ed-x { display: block; }
    .shots figure { cursor: grab; }
    .shots figure.ed-drag { opacity: .35; }
    .shots figure.ed-over { box-shadow: -6px 0 0 #ff7000; }
    .shots.ed-over { outline: 2px dashed #ff7000; }
    .ed-add { background: #2c221c; color: #fff; border: 1px dashed #8c7a66; border-radius: 999px; padding: .5vh 1vw;
      cursor: pointer; font-size: 14px; }
    #ed-pick { position: fixed; inset: 8vh 8vw; z-index: 60; background: #1d1612; border: 2px solid #ff7000;
      border-radius: 10px; padding: 12px; overflow: auto; display: none; }
    #ed-pick.on { display: block; }
    #ed-pick .grid { display: flex; flex-wrap: wrap; gap: 10px; margin-top: 10px; }
    #ed-pick figure { width: 120px; cursor: pointer; text-align: center; font: 12px system-ui; color: #efe4cf; }
    #ed-pick img { width: 120px; border-radius: 6px; }
    #ed-pick figure:hover img { box-shadow: 0 0 0 3px #ff7000; }
    .slide { padding-top: 6vh !important; }`;
  document.head.appendChild(css);

  const bar = document.createElement('div');
  bar.id = 'ed-bar';
  bar.innerHTML = '<b>EDIT MODE: click a text to change it; drag screenshots to move them; hover for ×</b>' +
    '<button id="ed-img">+ Screenshot</button><button id="ed-save">Save index.html</button>';
  document.body.appendChild(bar);
  const pick = document.createElement('div');
  pick.id = 'ed-pick';
  pick.innerHTML = '<button id="ed-close">Close</button> <span>Click a screenshot to add it to this section' +
    ' (or to swap the one you clicked)</span><div class="grid"></div>';
  document.body.appendChild(pick);
  let swap = null;
  IMGS.forEach(n => {
    const f = document.createElement('figure');
    f.innerHTML = `<img src="site/${n}.png" alt=""><div>${n}</div>`;
    f.onclick = () => {
      if (swap) { swap.querySelector('img').src = `site/${n}.png`; }
      else {
        const box = S[i].querySelector('.shots');
        if (!box) return;
        const nf = figure(n.replace(/-/g, ' '), `site/${n}.png`);
        box.appendChild(nf);
      }
      pick.classList.remove('on'); swap = null; fit(S[i]);
    };
    pick.querySelector('.grid').appendChild(f);
  });
  document.getElementById('ed-close').onclick = () => { pick.classList.remove('on'); swap = null; };
  document.getElementById('ed-img').onclick = () => { swap = null; pick.classList.add('on'); };

  function xbtn(el, after) {
    const b = document.createElement('button');
    b.className = 'ed-x'; b.textContent = '×'; b.title = 'Delete';
    b.onclick = e => { e.stopPropagation(); el.remove(); if (after) after(); };
    el.appendChild(b);
  }
  let dragged = null;
  function arm(f) {                                  /* a screenshot: draggable, deletable, swappable (double-click) */
    f.draggable = true;
    f.querySelector('figcaption').contentEditable = 'true';
    xbtn(f, () => fit(S[i]));
    f.addEventListener('dragstart', e => { dragged = f; f.classList.add('ed-drag'); e.dataTransfer.effectAllowed = 'move'; });
    f.addEventListener('dragend', () => { f.classList.remove('ed-drag'); dragged = null; fit(S[i]); });
    f.addEventListener('dragover', e => { if (dragged && dragged !== f) { e.preventDefault(); f.classList.add('ed-over'); } });
    f.addEventListener('dragleave', () => f.classList.remove('ed-over'));
    f.addEventListener('drop', e => {
      e.preventDefault(); e.stopPropagation(); f.classList.remove('ed-over');
      if (dragged && dragged !== f) f.parentNode.insertBefore(dragged, f);
    });
    f.querySelector('img').addEventListener('dblclick', () => { swap = f; pick.classList.add('on'); });
    f.querySelector('img').title = 'Drag to move, double-click to swap';
  }
  function figure(cap, src) {
    const f = document.createElement('figure');
    f.innerHTML = `<img src="${src}" alt="${cap}"><figcaption>${cap}</figcaption>`;
    arm(f);
    return f;
  }
  function armLi(li) { li.contentEditable = 'true'; xbtn(li); }
  S.forEach(s => {
    s.querySelectorAll('h1, h2, .sub, p').forEach(t => t.contentEditable = 'true');
    s.querySelectorAll('ul li').forEach(armLi);
    s.querySelectorAll('ul').forEach(ul => {
      const a = document.createElement('button');
      a.className = 'ed-add'; a.textContent = '+ bullet';
      a.onclick = () => { const li = document.createElement('li'); li.textContent = 'New point'; armLi(li);
        ul.insertBefore(li, a); li.focus(); };
      ul.appendChild(a);
    });
    const box = s.querySelector('.shots');
    if (box) {
      box.querySelectorAll('figure').forEach(arm);
      box.addEventListener('dragover', e => { if (dragged) { e.preventDefault(); box.classList.add('ed-over'); } });
      box.addEventListener('dragleave', () => box.classList.remove('ed-over'));
      box.addEventListener('drop', e => { e.preventDefault(); box.classList.remove('ed-over');
        if (dragged) box.appendChild(dragged); });
    }
  });

  document.getElementById('ed-save').onclick = () => {
    const doc = document.documentElement.cloneNode(true);
    doc.querySelectorAll('#ed-bar, #ed-pick, #ed-css, .ed-x, .ed-add, script[src="edit.js"]').forEach(n => n.remove());
    doc.querySelectorAll('[contenteditable]').forEach(n => n.removeAttribute('contenteditable'));
    doc.querySelectorAll('[draggable]').forEach(n => n.removeAttribute('draggable'));
    doc.querySelectorAll('img[title]').forEach(n => n.removeAttribute('title'));
    doc.querySelectorAll('.ed-drag, .ed-over').forEach(n => n.classList.remove('ed-drag', 'ed-over'));
    doc.querySelectorAll('.slide').forEach(n => { n.classList.remove('on', 'left'); n.removeAttribute('style'); });
    doc.querySelectorAll('.shots').forEach(n => n.removeAttribute('style'));
    doc.querySelectorAll('[class=""]').forEach(n => n.removeAttribute('class'));
    doc.querySelector('.dots').innerHTML = '';
    doc.querySelectorAll('.nav').forEach(n => n.removeAttribute('disabled'));
    const html = '<!DOCTYPE html>\n' + doc.outerHTML + '\n';
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([html], { type: 'text/html' }));
    a.download = 'index.html';
    a.click();
  };
})();
