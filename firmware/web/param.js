(function initSectionNav() {
    const fieldsets = document.querySelectorAll('fieldset');
    if (fieldsets.length < 2) return;
    const nav = document.createElement('div');
    nav.className = 'sec-nav';
    fieldsets.forEach((fs, idx) => {
        const leg = fs.querySelector('legend');
        if (!leg) return;
        const id = 'sec-' + idx;
        fs.id = id;
        const a = document.createElement('a');
        a.href = '#' + id;
        a.textContent = leg.textContent.replace(/Widget$/i, '').trim();
        nav.appendChild(a);
    });
    if (nav.children.length > 0) {
        fieldsets[0].parentNode.insertBefore(nav, fieldsets[0]);
    }
})();

document.querySelectorAll('.toggle-adv').forEach(toggle => {
    toggle.addEventListener('click', () => {
        const advContent = toggle.nextElementSibling;
        if (advContent.classList.contains('adv-content')) {
            advContent.classList.toggle('open');
            toggle.textContent = advContent.classList.contains('open')
                ? 'Hide Advanced Parameters'
                : 'Show Advanced Parameters';
        }
    });
});

(function initStockEditor() {
    const input = document.getElementById('stockList');
    if (!input) return;

    const MAX_STOCKS = 15;
    const PER_PAGE = 5;
    const MAX_PAGES = 3;
    const MAX_CHARS = 200;
    const BAD_CHAR_RE = /[^A-Za-z0-9.:/_&=\-\s]/g;

    // Hide the raw input; keep it synced for WiFiManager /paramsave
    input.style.display = 'none';
    input.removeAttribute('maxlength');

    const box = document.createElement('div');
    box.className = 'sv-box';
    box.innerHTML =
        '<div class="sv-bar">' +
            '<span class="sv-meta" id="sv-meta"></span>' +
            '<div class="sv-actions">' +
                '<a class="sv-ext" href="https://twelvedata.com/markets" target="_blank" rel="noopener">Twelve Data &#8599;</a>' +
                '<button type="button" class="sv-btn" id="sv-test">Test</button>' +
            '</div>' +
        '</div>' +
        '<div class="sv-chips" id="sv-chips"></div>' +
        '<div class="sv-msgs" id="sv-msgs"></div>';
    input.insertAdjacentElement('afterend', box);

    const metaEl = document.getElementById('sv-meta');
    const testBtn = document.getElementById('sv-test');
    const chipsEl = document.getElementById('sv-chips');
    const msgsEl = document.getElementById('sv-msgs');

    let pages = parseList(input.value);
    let liveResults = null;
    let statusMsg = null;
    let dragFrom = null;

    function sanitize(raw) {
        return raw.trim().replace(BAD_CHAR_RE, '').replace(/\s+/g, ' ').trim();
    }

    function parseList(str) {
        if (!str || !str.trim()) return [[]];
        const seen = new Set();
        const result = [];
        if (str.includes('|')) {
            const rawPages = str.split('|').slice(0, MAX_PAGES);
            for (const rp of rawPages) {
                const pageArr = [];
                for (const part of rp.split(',')) {
                    const clean = sanitize(part);
                    if (!clean) continue;
                    const k = clean.toUpperCase();
                    if (seen.has(k)) continue;
                    seen.add(k);
                    pageArr.push(clean);
                    if (pageArr.length >= PER_PAGE) break;
                }
                result.push(pageArr);
            }
        } else {
            const flat = [];
            for (const part of str.split(',')) {
                const clean = sanitize(part);
                if (!clean) continue;
                const k = clean.toUpperCase();
                if (seen.has(k)) continue;
                seen.add(k);
                flat.push(clean);
                if (flat.length >= MAX_STOCKS) break;
            }
            for (let i = 0; i < flat.length; i += PER_PAGE) {
                result.push(flat.slice(i, i + PER_PAGE));
            }
        }
        return result.length > 0 ? result : [[]];
    }

    function allSymbols() {
        const out = [];
        pages.forEach(p => p.forEach(s => out.push(s)));
        return out;
    }

    function symbolLookupUrl(sym) {
        const baseSym = sym.split('&')[0].trim().toUpperCase();
        const tvSym = baseSym.replace(/\//g, '').replace(/-/g, '.');
        return 'https://www.tradingview.com/symbols/' + encodeURIComponent(tvSym) + '/';
    }

    function esc(s) {
        return String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
    }

    function serializePages(pgList) {
        const nonEmpty = pgList.filter(p => p.length > 0);
        if (nonEmpty.length === 0) return '';
        if (nonEmpty.length === 1) return nonEmpty[0].join(',');
        return nonEmpty.map(p => p.join(',')).join('|');
    }

    function syncInput() {
        input.value = serializePages(pages);
        input.dispatchEvent(new Event('input', { bubbles: true }));
    }

    function render(focusPageIdx) {
        if (pages.length === 0) pages = [[]];
        syncInput();

        const syms = allSymbols();
        const count = syms.length;
        const activePagesCount = pages.filter(p => p.length > 0).length;
        const charLen = input.value.length;

        metaEl.textContent = count + ' / ' + MAX_STOCKS + ' symbols · ' + activePagesCount + ' page' + (activePagesCount === 1 ? '' : 's') + (count > 1 ? ' · drag to reorder' : '');
        metaEl.className = 'sv-meta ' + (charLen > MAX_CHARS ? 'err' : (count > 0 ? 'ok' : ''));
        testBtn.disabled = (count === 0);

        chipsEl.innerHTML = '';
        pages.forEach((pageArr, pIdx) => {
            const pageCard = document.createElement('div');
            pageCard.className = 'sv-page';
            pageCard.dataset.page = String(pIdx);

            const hdr = document.createElement('div');
            hdr.className = 'sv-page-hdr';
            const delPageBtn = (pageArr.length === 0 && pages.length > 1)
                ? '<button type="button" class="sv-page-del" data-del-page="' + pIdx + '">Remove page</button>'
                : '';
            hdr.innerHTML =
                '<span class="sv-page-title">Page ' + (pIdx + 1) + '</span>' +
                '<span class="sv-page-right">' + delPageBtn + '<span class="sv-page-cnt">' + pageArr.length + ' / ' + PER_PAGE + ' orbs</span></span>';
            pageCard.appendChild(hdr);

            const row = document.createElement('div');
            row.className = 'sv-page-row';

            pageArr.forEach((sym, sIdx) => {
                const orbNum = sIdx + 1;
                const chip = document.createElement('span');
                let cls = 'sv-chip';
                let infoText = '';
                let titleText = 'Open ' + sym + ' on TradingView';
                const live = liveResults && liveResults.get(sym.toUpperCase());
                if (live) {
                    if (live.ok) {
                        cls += ' ok';
                        const pr = live.price ? (live.currency === 'EUR' ? '€' : (live.currency === 'GBP' ? '£' : '$')) + live.price : 'OK';
                        infoText = '✓ ' + pr;
                        titleText = (live.name ? live.name + ' (' + pr + ')' : sym) + ' — open on TradingView';
                    } else {
                        cls += ' err';
                        infoText = '✗ ' + (live.code === 429 ? 'rate limit' : 'invalid');
                        titleText = (live.error || 'Not found on Twelve Data') + ' — click to check on TradingView';
                    }
                }
                chip.className = cls;
                chip.draggable = true;
                chip.dataset.page = String(pIdx);
                chip.dataset.slot = String(sIdx);
                chip.innerHTML =
                    '<span class="sv-orb" title="Orb ' + orbNum + '">' + orbNum + '</span>' +
                    '<span class="sv-grip" title="Drag to reorder">&#8942;&#8942;</span>' +
                    '<a href="' + symbolLookupUrl(sym) + '" target="_blank" rel="noopener" title="' + esc(titleText) + '">' + esc(sym) + '</a>' +
                    (infoText ? '<span class="sv-info">' + esc(infoText) + '</span>' : '') +
                    '<span class="sv-x" data-page="' + pIdx + '" data-slot="' + sIdx + '" title="Remove">×</span>';
                row.appendChild(chip);
            });

            for (let slot = pageArr.length; slot < PER_PAGE; slot++) {
                const empty = document.createElement('span');
                empty.className = 'sv-slot-empty';
                empty.dataset.page = String(pIdx);
                empty.textContent = 'Orb ' + (slot + 1);
                row.appendChild(empty);
            }

            pageCard.appendChild(row);

            if (pageArr.length < PER_PAGE) {
                const addRow = document.createElement('div');
                addRow.className = 'sv-page-add';
                addRow.innerHTML =
                    '<input type="text" class="sv-page-input" data-add-page="' + pIdx + '" placeholder="Add to Page ' + (pIdx + 1) + ' (e.g. AAPL, BTC/USD)">' +
                    '<button type="button" class="sv-btn primary sv-page-add-btn" data-add-page="' + pIdx + '">+ Add</button>';
                pageCard.appendChild(addRow);
            }

            chipsEl.appendChild(pageCard);
        });

        if (pages.length < MAX_PAGES) {
            const addPageBtn = document.createElement('button');
            addPageBtn.type = 'button';
            addPageBtn.className = 'sv-add-page';
            addPageBtn.textContent = '+ Add Page ' + (pages.length + 1);
            addPageBtn.addEventListener('click', () => {
                if (pages.length < MAX_PAGES) {
                    pages.push([]);
                    render(pages.length - 1);
                }
            });
            chipsEl.appendChild(addPageBtn);
        }

        let msgHtml = '';
        if (charLen > MAX_CHARS) {
            msgHtml += '<div class="err">✕ List exceeds ' + MAX_CHARS + ' characters (' + charLen + '/' + MAX_CHARS + ').</div>';
        }
        if (statusMsg) {
            msgHtml += '<div class="' + statusMsg.cls + '">' + esc(statusMsg.text) + '</div>';
        }
        msgsEl.innerHTML = msgHtml;

        if (typeof focusPageIdx === 'number') {
            const inp = chipsEl.querySelector('.sv-page-input[data-add-page="' + focusPageIdx + '"]');
            if (inp) inp.focus();
        }
    }

    function addToPage(pIdx, inputEl) {
        if (!inputEl || !pages[pIdx]) return;
        const raw = inputEl.value;
        if (!raw.trim()) return;
        const parts = raw.split(',');
        let added = 0;
        let skippedMsg = '';
        const existing = new Set(allSymbols().map(s => s.toUpperCase()));

        for (const p of parts) {
            const clean = sanitize(p);
            if (!clean) continue;
            const k = clean.toUpperCase();
            if (existing.has(k)) {
                skippedMsg = clean + ' is already in the list.';
                continue;
            }
            if (pages[pIdx].length >= PER_PAGE) {
                skippedMsg = 'Page ' + (pIdx + 1) + ' is full (5 orbs max).';
                break;
            }
            if (allSymbols().length >= MAX_STOCKS) {
                skippedMsg = 'Maximum ' + MAX_STOCKS + ' symbols reached.';
                break;
            }
            const trial = pages.map(pg => pg.slice());
            trial[pIdx].push(clean);
            if (serializePages(trial).length > MAX_CHARS) {
                skippedMsg = 'Maximum ' + MAX_CHARS + '-character limit reached.';
                break;
            }
            pages[pIdx].push(clean);
            existing.add(k);
            added++;
        }

        inputEl.value = '';
        if (added > 0) {
            liveResults = null;
            statusMsg = skippedMsg ? { cls: 'warn', text: skippedMsg } : null;
        } else if (skippedMsg) {
            statusMsg = { cls: 'warn', text: skippedMsg };
        }
        render(pages[pIdx].length < PER_PAGE ? pIdx : undefined);
    }

    chipsEl.addEventListener('keydown', e => {
        if (e.key === 'Enter' && e.target.classList.contains('sv-page-input')) {
            e.preventDefault();
            const pIdx = parseInt(e.target.getAttribute('data-add-page'), 10);
            if (!isNaN(pIdx)) addToPage(pIdx, e.target);
        }
    });

    chipsEl.addEventListener('click', e => {
        const addBtn = e.target.closest('.sv-page-add-btn');
        if (addBtn) {
            const pIdx = parseInt(addBtn.getAttribute('data-add-page'), 10);
            const inp = chipsEl.querySelector('.sv-page-input[data-add-page="' + pIdx + '"]');
            if (!isNaN(pIdx) && inp) addToPage(pIdx, inp);
            return;
        }
        const delPg = e.target.closest('.sv-page-del');
        if (delPg) {
            const pIdx = parseInt(delPg.getAttribute('data-del-page'), 10);
            if (!isNaN(pIdx) && pIdx >= 0 && pIdx < pages.length && pages[pIdx].length === 0 && pages.length > 1) {
                pages.splice(pIdx, 1);
                render();
            }
            return;
        }
        const x = e.target.closest('.sv-x');
        if (x) {
            const pIdx = parseInt(x.getAttribute('data-page'), 10);
            const sIdx = parseInt(x.getAttribute('data-slot'), 10);
            if (!isNaN(pIdx) && !isNaN(sIdx) && pages[pIdx] && sIdx >= 0 && sIdx < pages[pIdx].length) {
                pages[pIdx].splice(sIdx, 1);
                statusMsg = null;
                render();
            }
            return;
        }
    });

    chipsEl.addEventListener('dragstart', e => {
        const chip = e.target.closest('.sv-chip');
        if (!chip) return;
        dragFrom = { page: parseInt(chip.dataset.page, 10), slot: parseInt(chip.dataset.slot, 10) };
        chip.classList.add('dragging');
        e.dataTransfer.effectAllowed = 'move';
        e.dataTransfer.setData('text/plain', dragFrom.page + ':' + dragFrom.slot);
    });
    chipsEl.addEventListener('dragover', e => {
        if (!dragFrom) return;
        const target = e.target.closest('.sv-chip, .sv-slot-empty, .sv-page');
        if (!target) return;
        e.preventDefault();
        e.dataTransfer.dropEffect = 'move';
        chipsEl.querySelectorAll('.drag-over').forEach(el => {
            if (el !== target) el.classList.remove('drag-over');
        });
        target.classList.add('drag-over');
    });
    chipsEl.addEventListener('dragleave', e => {
        const target = e.target.closest('.sv-chip, .sv-slot-empty, .sv-page');
        if (target) target.classList.remove('drag-over');
    });
    chipsEl.addEventListener('drop', e => {
        if (!dragFrom) return;
        const chipTarget = e.target.closest('.sv-chip');
        const pageTarget = e.target.closest('.sv-page');
        if (!pageTarget) return;
        e.preventDefault();

        const fromP = dragFrom.page;
        const fromS = dragFrom.slot;
        const toP = parseInt(pageTarget.dataset.page, 10);
        if (isNaN(toP) || !pages[fromP] || !pages[toP]) { dragFrom = null; return; }

        if (chipTarget) {
            const toS = parseInt(chipTarget.dataset.slot, 10);
            if (fromP === toP) {
                if (fromS !== toS) {
                    const [moved] = pages[fromP].splice(fromS, 1);
                    pages[toP].splice(toS, 0, moved);
                }
            } else if (pages[toP].length < PER_PAGE) {
                const [moved] = pages[fromP].splice(fromS, 1);
                pages[toP].splice(toS, 0, moved);
            } else {
                // Target page full -> swap the two chips cleanly without shifting other pages
                const tmp = pages[toP][toS];
                pages[toP][toS] = pages[fromP][fromS];
                pages[fromP][fromS] = tmp;
            }
        } else if (fromP !== toP) {
            if (pages[toP].length < PER_PAGE) {
                const [moved] = pages[fromP].splice(fromS, 1);
                pages[toP].push(moved);
            } else {
                statusMsg = { cls: 'warn', text: 'Page ' + (toP + 1) + ' is full — drop onto a symbol to swap.' };
            }
        }
        dragFrom = null;
        render();
    });
    chipsEl.addEventListener('dragend', () => {
        dragFrom = null;
        chipsEl.querySelectorAll('.dragging, .drag-over').forEach(el => {
            el.classList.remove('dragging', 'drag-over');
        });
    });

    testBtn.addEventListener('click', async () => {
        const syms = allSymbols();
        if (syms.length === 0) return;
        testBtn.disabled = true;
        const origLabel = testBtn.textContent;
        testBtn.textContent = 'Testing...';
        liveResults = null;
        statusMsg = { cls: 'info', text: 'Checking ' + syms.length + ' symbol' + (syms.length === 1 ? '' : 's') + ' on Twelve Data...' };
        render();
        try {
            const resp = await fetch('/stocks/validate', {
                method: 'POST',
                headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
                body: 'symbols=' + encodeURIComponent(syms.join(','))
            });
            const data = await resp.json();
            if (!resp.ok || !data.ok) {
                statusMsg = { cls: 'err', text: 'Test failed: ' + (data.error || resp.statusText) };
            } else {
                liveResults = new Map();
                let okCnt = 0;
                let failCnt = 0;
                (data.results || []).forEach(r => {
                    liveResults.set((r.input || '').toUpperCase(), r);
                    if (r.ok) okCnt++; else failCnt++;
                });
                statusMsg = failCnt === 0
                    ? { cls: 'ok', text: 'All ' + okCnt + ' symbols verified on Twelve Data.' }
                    : { cls: 'err', text: okCnt + '/' + (okCnt + failCnt) + ' valid — click any red symbol to check on Twelve Data.' };
            }
        } catch (err) {
            statusMsg = { cls: 'err', text: 'Test failed: ' + err.message };
        } finally {
            testBtn.textContent = origLabel;
            testBtn.disabled = false;
            render();
        }
    });

    render();
})();

(function initHostnameField() {
    const el = document.getElementById('hostname');
    if (!el) return;
    el.placeholder = 'e.g. infoorbs (blank = default)';
    el.setAttribute('autocomplete', 'off');
})();

(function initPortalAuthFields() {
    const authEl = document.getElementById('portalAuth');
    const userEl = document.getElementById('portalUser');
    const passEl = document.getElementById('portalPass');
    const keyEl = document.getElementById('portalApiKey');
    if (userEl) {
        userEl.setAttribute('autocomplete', 'off');
    }
    if (passEl) {
        passEl.type = 'password';
        passEl.setAttribute('autocomplete', 'new-password');
    }
    if (keyEl) {
        keyEl.setAttribute('autocomplete', 'off');
        keyEl.placeholder = 'Optional token for X-API-Key header';
        const genBtn = document.createElement('button');
        genBtn.type = 'button';
        genBtn.textContent = 'Generate Key';
        genBtn.style.cssText = 'margin-top:6px;width:auto;padding:5px 10px;font-size:12px;background:#26323e;border:1px solid #3c4d5e;border-radius:6px;color:#dbe7f3;cursor:pointer;';
        genBtn.addEventListener('click', () => {
            const bytes = new Uint8Array(16);
            if (window.crypto && window.crypto.getRandomValues) {
                window.crypto.getRandomValues(bytes);
            } else {
                for (let i = 0; i < bytes.length; i++) bytes[i] = Math.floor(Math.random() * 256);
            }
            keyEl.value = Array.from(bytes, b => b.toString(16).padStart(2, '0')).join('');
            keyEl.dispatchEvent(new Event('input', { bubbles: true }));
        });
        keyEl.insertAdjacentElement('afterend', genBtn);
    }
    if (authEl) {
        const userRow = userEl ? userEl.closest('.param-string, .param') : null;
        const passRow = passEl ? passEl.closest('.param-string, .param') : null;
        const keyRow = keyEl ? keyEl.closest('.param-string, .param') : null;
        const syncVisibility = () => {
            const show = !!authEl.checked;
            if (userRow) userRow.style.display = show ? '' : 'none';
            if (passRow) passRow.style.display = show ? '' : 'none';
            if (keyRow) keyRow.style.display = show ? '' : 'none';
        };
        authEl.addEventListener('change', syncVisibility);
        syncVisibility();
    }
})();

(function initNightWidgetControls() {
    const pauseEl = document.getElementById('nightPauseCyc');
    const nightSel = document.getElementById('nightWidget');
    if (!pauseEl || !nightSel) return;

    const pauseRow = pauseEl.closest('.param');
    const nightRow = nightSel.closest('.param');
    if (pauseRow && nightRow && pauseRow.parentNode === nightRow.parentNode) {
        pauseRow.insertAdjacentElement('afterend', nightRow);
    }

    const syncNightWidget = () => {
        const enabled = !!pauseEl.checked;
        nightSel.disabled = !enabled;
        if (nightRow) {
            nightRow.style.opacity = enabled ? '' : '0.45';
        }
    };

    pauseEl.addEventListener('change', syncNightWidget);
    syncNightWidget();

    const form = nightSel.closest('form');
    if (form) {
        form.addEventListener('submit', () => {
            nightSel.disabled = false;
        });
    }
})();

(function initNightTimePickers() {
    ['dimStartTime', 'dimEndTime'].forEach(id => {
        const el = document.getElementById(id);
        if (!el) return;
        const m = String(el.value || '').trim().match(/^(\d{1,2}):(\d{2})$/);
        if (m) {
            el.value = m[1].padStart(2, '0') + ':' + m[2];
        }
        el.type = 'time';
    });

    const nightToggleEl = document.getElementById('nightmode');
    const schedEl = document.getElementById('nightSchedule');
    if (!schedEl) return;
    const findRow = id => {
        const el = document.getElementById(id);
        return el ? el.closest('.param, .param-string') : null;
    };
    const latEl = document.getElementById('nightLat');
    const lonEl = document.getElementById('nightLon');
    const lonRow = findRow('nightLon');
    if (latEl && lonEl && lonRow) {
        const wrap = document.createElement('div');
        wrap.className = 'param';
        wrap.id = 'nightGeoRow';
        wrap.style.marginTop = '4px';
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'btn-secondary';
        btn.style.cssText = 'width:auto;padding:6px 12px;font-size:13px;';
        btn.textContent = 'Look up Lat / Lon';
        const status = document.createElement('span');
        status.style.cssText = 'margin-left:10px;font-size:12px;opacity:0.8;';
        wrap.appendChild(btn);
        wrap.appendChild(status);
        lonRow.insertAdjacentElement('afterend', wrap);

        const applyCoords = (lat, lon, label) => {
            latEl.value = Number(lat).toFixed(4);
            lonEl.value = Number(lon).toFixed(4);
            latEl.dispatchEvent(new Event('input', { bubbles: true }));
            lonEl.dispatchEvent(new Event('input', { bubbles: true }));
            latEl.dispatchEvent(new Event('change', { bubbles: true }));
            lonEl.dispatchEvent(new Event('change', { bubbles: true }));
            status.textContent = (label ? label + ' ' : '') + '(' + latEl.value + ', ' + lonEl.value + ')';
            btn.disabled = false;
        };

        const lookupByIp = async () => {
            try {
                const r = await fetch('https://ipwho.is/');
                const d = await r.json();
                if (d && d.success !== false && d.latitude != null && d.longitude != null) {
                    applyCoords(d.latitude, d.longitude, [d.city, d.region_code].filter(Boolean).join(', '));
                    return;
                }
            } catch (_) {}
            try {
                const r = await fetch('https://get.geojs.io/v1/ip/geo.json');
                const d = await r.json();
                if (d && d.latitude != null && d.longitude != null) {
                    applyCoords(d.latitude, d.longitude, d.city || '');
                    return;
                }
            } catch (_) {}
            status.textContent = 'Lookup failed — enter coordinates manually.';
            btn.disabled = false;
        };

        btn.addEventListener('click', () => {
            btn.disabled = true;
            status.textContent = 'Looking up location...';
            if (window.isSecureContext && navigator.geolocation) {
                navigator.geolocation.getCurrentPosition(
                    pos => applyCoords(pos.coords.latitude, pos.coords.longitude, 'Browser GPS'),
                    () => lookupByIp(),
                    { timeout: 5000 }
                );
            } else {
                lookupByIp();
            }
        });
    }

    const syncSchedule = () => {
        const enabled = !nightToggleEl || !!nightToggleEl.checked;
        const isSun = String(schedEl.value) === '1';
        const schedRow = findRow('nightSchedule');
        if (schedRow) schedRow.style.display = enabled ? '' : 'none';
        ['dimStartTime', 'dimEndTime'].forEach(id => {
            const row = findRow(id);
            if (row) row.style.display = (enabled && !isSun) ? '' : 'none';
        });
        ['nightSunOff', 'nightLat', 'nightLon'].forEach(id => {
            const row = findRow(id);
            if (row) row.style.display = (enabled && isSun) ? '' : 'none';
        });
        const geoRow = document.getElementById('nightGeoRow');
        if (geoRow) geoRow.style.display = (enabled && isSun) ? '' : 'none';
    };
    schedEl.addEventListener('change', syncSchedule);
    if (nightToggleEl) nightToggleEl.addEventListener('change', syncSchedule);
    syncSchedule();
})();

(function initDurationToggles() {
    [['stockAutoPag', 'stockPaginate'], ['widgetAutoCyc', 'widgetCycDelay'], ['weatherAutoCyc', 'weatherCycSec']].forEach(([toggleId, durId]) => {
        const toggleEl = document.getElementById(toggleId);
        const durEl = document.getElementById(durId);
        if (!toggleEl || !durEl) return;

        const durRow = durEl.closest('.param');
        const sync = () => {
            const enabled = !!toggleEl.checked;
            durEl.disabled = !enabled;
            if (durRow) {
                durRow.style.opacity = enabled ? '' : '0.45';
            }
        };
        toggleEl.addEventListener('change', sync);
        sync();

        const form = durEl.closest('form');
        if (form) {
            form.addEventListener('submit', () => {
                durEl.disabled = false;
            });
        }
    });
})();

(function initBootScreenEditor() {
    const modeEl = document.getElementById('bootMode');
    const durEl = document.getElementById('bootDuration');
    const statusEl = document.getElementById('bootShowStatus');
    const textEl = document.getElementById('welcomeText');
    if (!modeEl || !textEl) return;

    const durRow = durEl ? durEl.closest('.param') : null;
    const statusRow = statusEl ? statusEl.closest('.param') : null;
    const textRow = textEl.closest('.param-string, .param');
    if (durEl) {
        durEl.min = '0';
        durEl.max = '30';
    }

    // Hide raw pipe-delimited input & its label; keep synced for /paramsave
    textEl.style.display = 'none';
    if (textRow) {
        const lbl = textRow.querySelector('label');
        if (lbl) lbl.style.display = 'none';
    }

    const defaultNote = document.createElement('div');
    defaultNote.className = 'bs-note';
    defaultNote.textContent = 'Default mode shows Welcome, InfoOrbs version, and WiFi/loading status.';
    const modeRow = modeEl.closest('.param');
    if (modeRow) modeRow.insertAdjacentElement('afterend', defaultNote);

    const wrap = document.createElement('div');
    wrap.className = 'bs-wrap';
    wrap.innerHTML =
        '<div class="bs-head">' +
            '<span class="bs-head-lbl">Per-Orb Content (Click or drop an image on any orb)</span>' +
            '<button type="button" class="bs-preview-btn" id="bs-preview">Preview on Device</button>' +
        '</div>' +
        '<div class="bs-rows" id="bs-rows"></div>' +
        '<input type="file" id="bs-file" accept="image/*" style="display:none">' +
        '<div class="bs-status" id="bs-status"></div>';
    textEl.insertAdjacentElement('afterend', wrap);

    const rowsEl = document.getElementById('bs-rows');
    const fileInput = document.getElementById('bs-file');
    const statusMsg = document.getElementById('bs-status');
    const previewBtn = document.getElementById('bs-preview');

    let orbTexts = ['', '', '', '', ''];
    const rawParts = String(textEl.value || '').split('|');
    for (let i = 0; i < 5; i++) {
        orbTexts[i] = (rawParts[i] || '').trim();
    }
    let splashMask = 0;
    let imgCacheBust = Date.now();
    let uploadIdx = 0;

    function syncHidden() {
        let lastNonEmpty = -1;
        for (let i = 0; i < 5; i++) {
            if (orbTexts[i].trim()) lastNonEmpty = i;
        }
        textEl.value = lastNonEmpty >= 0 ? orbTexts.slice(0, lastNonEmpty + 1).map(s => s.replace(/\|/g, '').trim()).join('|') : '';
        textEl.dispatchEvent(new Event('input', { bubbles: true }));
    }

    function toOrbJpeg(file) {
        return new Promise((resolve, reject) => {
            const img = new Image();
            const url = URL.createObjectURL(file);
            img.onload = () => {
                URL.revokeObjectURL(url);
                const side = Math.min(img.width, img.height);
                const sx = Math.floor((img.width - side) / 2);
                const sy = Math.floor((img.height - side) / 2);
                const c = document.createElement('canvas');
                c.width = 240;
                c.height = 240;
                const ctx = c.getContext('2d');
                ctx.fillStyle = '#000';
                ctx.fillRect(0, 0, 240, 240);
                ctx.drawImage(img, sx, sy, side, side, 0, 0, 240, 240);
                c.toBlob(blob => blob ? resolve(blob) : reject(new Error('JPEG encode failed')), 'image/jpeg', 0.85);
            };
            img.onerror = () => {
                URL.revokeObjectURL(url);
                reject(new Error('Could not decode image'));
            };
            img.src = url;
        });
    }

    async function uploadOrbImage(idx, file) {
        if (!file) return;
        statusMsg.textContent = 'Cropping & uploading image for Orb ' + (idx + 1) + '...';
        try {
            const blob = await toOrbJpeg(file);
            const fd = new FormData();
            fd.append('/splash/', blob, idx + '.jpg');
            const r = await fetch('/upload', { method: 'POST', body: fd });
            if (!r.ok) throw new Error('HTTP ' + r.status);
            splashMask |= (1 << idx);
            orbTexts[idx] = '';
            syncHidden();
            imgCacheBust = Date.now();
            statusMsg.textContent = 'Uploaded Orb ' + (idx + 1) + ' image.';
            renderRows();
        } catch (e) {
            statusMsg.textContent = 'Upload failed: ' + e.message;
        }
    }

    async function deleteOrbImage(idx) {
        statusMsg.textContent = 'Removing Orb ' + (idx + 1) + ' image...';
        try {
            const r = await fetch('/delete?file=' + idx + '.jpg&dir=%2Fsplash%2F');
            if (!r.ok) throw new Error('HTTP ' + r.status);
            splashMask &= ~(1 << idx);
            statusMsg.textContent = 'Removed Orb ' + (idx + 1) + ' image.';
            renderRows();
        } catch (e) {
            statusMsg.textContent = 'Remove failed: ' + e.message;
        }
    }

    function renderRows() {
        rowsEl.innerHTML = '';
        for (let i = 0; i < 5; i++) {
            const hasImg = (splashMask & (1 << i)) !== 0;
            const txt = orbTexts[i];

            const row = document.createElement('div');
            row.className = 'bs-row';

            const orb = document.createElement('div');
            orb.className = 'bs-orb' + (hasImg ? ' has-img' : (txt ? ' has-txt' : ''));
            orb.title = 'Click or drop an image for Orb ' + (i + 1);
            if (hasImg) {
                const img = document.createElement('img');
                img.src = '/download?path=/splash/' + i + '.jpg&t=' + imgCacheBust;
                orb.appendChild(img);
            } else {
                orb.textContent = txt ? txt.slice(0, 12) : '+';
            }
            orb.addEventListener('click', () => { uploadIdx = i; fileInput.click(); });
            orb.addEventListener('dragover', e => { e.preventDefault(); orb.classList.add('hover'); });
            orb.addEventListener('dragleave', () => orb.classList.remove('hover'));
            orb.addEventListener('drop', e => {
                e.preventDefault();
                orb.classList.remove('hover');
                if (e.dataTransfer.files && e.dataTransfer.files[0]) {
                    uploadOrbImage(i, e.dataTransfer.files[0]);
                }
            });

            const mid = document.createElement('div');
            mid.className = 'bs-mid';
            const nameLbl = document.createElement('span');
            nameLbl.className = 'bs-orb-name';
            nameLbl.textContent = 'Orb ' + (i + 1) + (hasImg ? ' · Image' : (txt ? ' · Text' : ' · Blank'));
            mid.appendChild(nameLbl);

            if (hasImg) {
                const hint = document.createElement('span');
                hint.className = 'bs-img-hint';
                hint.textContent = 'Click or drop image on orb to replace';
                mid.appendChild(hint);
            } else {
                const inp = document.createElement('input');
                inp.type = 'text';
                inp.className = 'bs-txt';
                inp.maxLength = 15;
                inp.value = txt;
                inp.placeholder = 'Text (or click orb to upload image)';
                inp.addEventListener('input', () => {
                    orbTexts[i] = inp.value.replace(/\|/g, '');
                    syncHidden();
                    const clean = orbTexts[i].trim();
                    orb.className = 'bs-orb' + (clean ? ' has-txt' : '');
                    orb.textContent = clean ? clean.slice(0, 12) : '+';
                    nameLbl.textContent = 'Orb ' + (i + 1) + (clean ? ' · Text' : ' · Blank');
                });
                mid.appendChild(inp);
            }

            row.appendChild(orb);
            row.appendChild(mid);
            if (hasImg) {
                const btns = document.createElement('div');
                btns.className = 'bs-btns';
                const delBtn = document.createElement('button');
                delBtn.type = 'button';
                delBtn.className = 'bs-del-btn';
                delBtn.title = 'Remove image';
                delBtn.innerHTML = '&times;';
                delBtn.addEventListener('click', () => deleteOrbImage(i));
                btns.appendChild(delBtn);
                row.appendChild(btns);
            }
            rowsEl.appendChild(row);
        }
    }

    fileInput.addEventListener('change', () => {
        if (fileInput.files && fileInput.files[0]) {
            uploadOrbImage(uploadIdx, fileInput.files[0]);
            fileInput.value = '';
        }
    });

    previewBtn.addEventListener('click', async () => {
        syncHidden();
        previewBtn.disabled = true;
        previewBtn.textContent = 'Previewing...';
        statusMsg.textContent = 'Previewing current boot screen on device...';
        try {
            const body = 'mode=' + encodeURIComponent(modeEl.value) +
                '&duration=' + encodeURIComponent(durEl ? durEl.value : '3') +
                '&text=' + encodeURIComponent(textEl.value);
            await fetch('/boot/preview', {
                method: 'POST',
                headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
                body: body
            });
        } catch (e) {
            statusMsg.textContent = 'Preview failed: ' + e.message;
        } finally {
            setTimeout(() => {
                previewBtn.disabled = false;
                previewBtn.textContent = 'Preview on Device';
            }, 1500);
        }
    });

    function syncModeVisibility() {
        const isCustom = String(modeEl.value) === '1';
        defaultNote.style.display = isCustom ? 'none' : '';
        if (durRow) durRow.style.display = '';
        if (statusRow) statusRow.style.display = isCustom ? '' : 'none';
        if (textRow) textRow.style.display = isCustom ? '' : 'none';
    }

    modeEl.addEventListener('change', syncModeVisibility);
    syncModeVisibility();
    rowsEl.innerHTML = '<div class="bs-note" style="padding:8px 0;">Loading boot screen...</div>';

    fetch('/splash/status')
        .then(r => r.json())
        .then(d => {
            if (d && typeof d.mask === 'number') {
                splashMask = d.mask;
                for (let i = 0; i < 5; i++) {
                    if ((splashMask & (1 << i)) !== 0) {
                        orbTexts[i] = '';
                    }
                }
            }
            syncHidden();
            renderRows();
        })
        .catch(() => {
            syncHidden();
            renderRows();
        });
})();

(function initFiveZoneTable() {
    const first = document.getElementById('5zoZoneName0');
    if (!first) return;
    const firstRow = first.closest('.param-string, .param');
    if (!firstRow) return;

    const bizEl = document.getElementById('showBizHours');
    const wrap = document.createElement('div');
    wrap.className = 'fz-wrap';
    wrap.innerHTML =
        '<table class="fz-tbl">' +
            '<thead><tr>' +
                '<th>Orb</th>' +
                '<th>Label</th>' +
                '<th>Timezone (IANA)</th>' +
                '<th>Start</th>' +
                '<th>End</th>' +
            '</tr></thead>' +
            '<tbody id="fz-body"></tbody>' +
        '</table>' +
        '<div class="fz-legend" id="fz-legend">' +
            'Business hours (24h): ' +
            '<span class="fz-dot" style="background:#2edc7a"></span>In hours &nbsp;' +
            '<span class="fz-dot" style="background:#ff5252"></span>After hours &nbsp;' +
            '<span class="fz-dot" style="background:#ffd43b"></span>Weekend' +
        '</div>';
    firstRow.parentNode.insertBefore(wrap, firstRow);

    const tbody = document.getElementById('fz-body');
    const legend = document.getElementById('fz-legend');
    const hrCells = [];
    const hrInputs = [];

    function moveInput(id, td, label, placeholder, minVal, maxVal) {
        const el = document.getElementById(id);
        if (!el) return null;
        const origRow = el.closest('.param-string, .param');
        if (origRow && origRow.getAttribute('data-restart') === '1') {
            td.setAttribute('data-restart', '1');
        }
        el.dataset.label = label;
        if (placeholder) el.placeholder = placeholder;
        if (minVal !== undefined) el.min = String(minVal);
        if (maxVal !== undefined) el.max = String(maxVal);
        td.appendChild(el);
        if (origRow) origRow.style.display = 'none';
        return el;
    }

    for (let i = 0; i < 5; i++) {
        const tr = document.createElement('tr');
        const tdOrb = document.createElement('td');
        tdOrb.className = 'fz-orb';
        tdOrb.textContent = String(i + 1);

        const tdName = document.createElement('td');
        const tdTz = document.createElement('td');
        const tdStart = document.createElement('td');
        tdStart.className = 'fz-hr';
        const tdEnd = document.createElement('td');
        tdEnd.className = 'fz-hr';

        moveInput('5zoZoneName' + i, tdName, 'Orb ' + (i + 1) + ' Label', 'e.g. NYC');
        moveInput('5zoZoneInfo' + i, tdTz, 'Orb ' + (i + 1) + ' Timezone', 'America/New_York');
        const startInp = moveInput('5zoZoneWstart' + i, tdStart, 'Orb ' + (i + 1) + ' Work Start', '9', 0, 23);
        const endInp = moveInput('5zoZoneWend' + i, tdEnd, 'Orb ' + (i + 1) + ' Work End', '17', 0, 24);

        hrCells.push(tdStart, tdEnd);
        if (startInp) hrInputs.push(startInp);
        if (endInp) hrInputs.push(endInp);

        tr.appendChild(tdOrb);
        tr.appendChild(tdName);
        tr.appendChild(tdTz);
        tr.appendChild(tdStart);
        tr.appendChild(tdEnd);
        tbody.appendChild(tr);
    }

    const syncBiz = () => {
        const on = !bizEl || !!bizEl.checked;
        hrCells.forEach(td => td.classList.toggle('off', !on));
        hrInputs.forEach(inp => { inp.disabled = !on; });
        if (legend) legend.style.display = on ? '' : 'none';
    };

    if (bizEl) {
        bizEl.addEventListener('change', syncBiz);
    }
    syncBiz();

    const form = wrap.closest('form');
    if (form) {
        form.addEventListener('submit', () => {
            hrInputs.forEach(inp => { inp.disabled = false; });
        });
    }
})();

(function initUnsavedChangesGuard() {
    const form = document.querySelector("form[action='/paramsave'], form[action='paramsave']") || document.querySelector('form');
    if (!form) return;

    function getFieldVal(el) {
        return (el.type === 'checkbox' || el.type === 'radio') ? (el.checked ? '1' : '0') : el.value;
    }

    function captureMap() {
        const map = new Map();
        form.querySelectorAll('input[name], select[name], textarea[name]').forEach(el => {
            map.set(el.name, getFieldVal(el));
        });
        return map;
    }

    function labelForField(el) {
        if (el.dataset && el.dataset.label) {
            return el.dataset.label;
        }
        const wrap = el.closest('.param, .param-string');
        if (wrap) {
            const lbl = wrap.querySelector('label');
            if (lbl) {
                const txt = (lbl.textContent || '').replace(/\s+/g, ' ').trim();
                if (txt) {
                    const shortTxt = txt.split(',')[0].replace(/\s*\[[^\]]*\]\s*/g, '').trim();
                    return shortTxt.length > 36 ? shortTxt.slice(0, 35) + '…' : shortTxt;
                }
            }
        }
        return el.name;
    }

    const initialMap = captureMap();
    const hintEl = document.getElementById('saveHint');
    let submitting = false;

    function getChangedFields() {
        const changed = [];
        form.querySelectorAll('input[name], select[name], textarea[name]').forEach(el => {
            const cur = getFieldVal(el);
            if (initialMap.has(el.name) && cur !== initialMap.get(el.name)) {
                changed.push({
                    el: el,
                    restart: !!el.closest('[data-restart="1"]'),
                    label: labelForField(el)
                });
            }
        });
        return changed;
    }

    function updateSaveHint() {
        if (!hintEl) return;
        const changed = getChangedFields();
        if (changed.length === 0) {
            hintEl.className = 'save-hint';
            hintEl.textContent = 'No unsaved changes.';
            return;
        }
        const rebootFields = changed.filter(c => c.restart);
        const noun = changed.length === 1 ? 'change' : 'changes';
        if (rebootFields.length === 0) {
            hintEl.className = 'save-hint live';
            hintEl.textContent = changed.length + ' unsaved ' + noun + ' — applies immediately (no restart).';
        } else {
            const names = rebootFields.slice(0, 3).map(c => c.label);
            const suffix = rebootFields.length > 3 ? ', +' + (rebootFields.length - 3) + ' more' : '';
            hintEl.className = 'save-hint reboot';
            hintEl.textContent = changed.length + ' unsaved ' + noun + ' — saving will restart Info Orbs (' + names.join(', ') + suffix + ').';
        }
    }

    function isDirty() {
        return !submitting && getChangedFields().length > 0;
    }

    form.addEventListener('input', updateSaveHint);
    form.addEventListener('change', updateSaveHint);
    updateSaveHint();

    form.addEventListener('submit', () => {
        submitting = true;
    });

    window.addEventListener('beforeunload', e => {
        if (!isDirty()) return;
        e.preventDefault();
        e.returnValue = '';
    });

    document.addEventListener('click', e => {
        const link = e.target.closest('a[href]');
        if (!link) return;
        const href = link.getAttribute('href') || '';
        if (!href || href.startsWith('#') || link.target === '_blank') return;
        if (isDirty() && !window.confirm('You have unsaved changes. Leave without saving?')) {
            e.preventDefault();
        }
    });
})();
