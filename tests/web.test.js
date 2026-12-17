const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

const html = fs.readFileSync('data/index.html', 'utf8');
const script = html.split('<script>')[1].split('</script>')[0];

function element() {
    const classes = new Set();
    return {
        children: [], style: {}, dataset: {}, listeners: {},
        classList: {
            add: c => classes.add(c), remove: c => classes.delete(c), contains: c => classes.has(c),
            toggle: (c, flag) => flag ? classes.add(c) : classes.delete(c)
        },
        set innerHTML(s) {
            this.children = s ? [element(), element()] : [];
        },
        setAttribute(k, v) {
            this[k] = v;
        },
        addEventListener(k, v) {
            this.listeners[k] = v;
        },
        appendChild(el) {
            this.children.push(el);
        },
        querySelector(q) {
            return this.children.find(el => el['data-sensor'] === q.split('"')[1]);
        }
    };
}

function page() {
    const elements = Object.fromEntries([...html.matchAll(/ id="([^"]+)"/g)].map(m => [m[1], element()]));
    const get = id => elements[id];
    const document = Object.assign(element(), {
        getElementById: get, createElement: element, querySelectorAll: () => [], querySelector: element
    });
    let clock = 0, socket, polls = 0;
    const intervals = new Set();

    class WebSocket {
        static OPEN = 1;

        constructor() {
            socket = this;
            this.readyState = 1;
        }

        close() {
            this.readyState = 3;
            this.onclose();
        }
    }

    const ctx = vm.createContext({
        document, window: {location: {hostname: 'localhost'}}, WebSocket, ArrayBuffer, Uint8Array, DataView,
        performance: {now: () => clock}, Date: {now: () => clock}, AbortController,
        setInterval(fn) {
            intervals.add(fn);
            return fn;
        }, clearInterval(fn) {
            intervals.delete(fn);
        },
        setTimeout() {
        }, clearTimeout() {
        },
        async fetch(url) {
            if (url === '/diagnostics') ++polls;
            return {ok: true, json: async () => ({state: 'LOCKED', baud: 115200, uart_status: 1, uptime_s: 120})};
        }
    });
    const run = text => vm.runInContext(text, ctx);
    run(script);
    const connect = () => {
        ctx.toggleWebSocket();
        socket.onopen();
    };
    connect();

    function send(bytes) {
        socket.onmessage({data: bytes.buffer});
    }

    function link() {
        send(Uint8Array.of(234, 12, 20, 196, 0, 96, 0, 0, 7, 2, 193, 90, 8, 1));
    }

    function advance(ms) {
        clock += ms;
        for (const fn of intervals) fn();
    }

    function flight(ms) {
        while (ms >= 500) {
            advance(500);
            link();
            ms -= 500;
        }
        advance(ms);
    }

    function gps(speed = 36, sats = 9, lat = 55, lon = 37) {
        const f = Uint8Array.of(234, 17, 2, ...Array(16).fill(0));
        const v = new DataView(f.buffer);
        v.setInt32(3, lat * 1e7);
        v.setInt32(7, lon * 1e7);
        v.setUint16(11, speed * 10);
        f[17] = sats;
        send(f);
    }

    const row = name => get('telemetry-list').children.find(el => el['data-sensor'] === name);
    return {
        get, ctx, run, gps, send, flight, advance, link, connect, document, row,
        polls: () => polls, close: () => socket.close(), traveled: () => run('gpsState.traveledM')
    };
}

test('slow GPS, average speed, inclusive 15 s limit and long gap', () => {
    const p = page();
    p.gps();
    p.flight(5632);
    p.gps();
    assert.ok(Math.abs(p.traveled() - 56.32) < 0.001);
    p.flight(15000);
    p.gps(0);
    assert.ok(Math.abs(p.traveled() - 131.32) < 0.001);
    p.flight(15001);
    p.gps(36);
    assert.ok(Math.abs(p.traveled() - 131.32) < 0.001);
});

test('loss of fix keeps last position, invalidates the interval and allows zero on one axis', () => {
    const p = page();
    p.gps(36, 8, 0, 37);
    p.flight(500);
    p.gps(0, 0, 0, 0);
    const pos = p.row('Latitude');
    assert.equal(pos.children[1].textContent, '0.000000');
    assert.ok(pos.classList.contains('stale'));
    assert.equal(p.row('Speed').children[1].textContent, '36 km/h');
    p.flight(500);
    p.gps();
    assert.equal(p.traveled(), 0);
    assert.ok(!pos.classList.contains('stale'));
    p.flight(15500);
    assert.ok(pos.classList.contains('stale'));
    assert.ok(!p.row('Uplink LQ').classList.contains('stale'));
});

test('two fillers, stalled socket or disconnect keep stale rows after link stats resume', () => {
    for (const reason of ['fillers', 'silence', 'disconnect']) {
        const p = page();
        p.gps();
        p.advance(300);
        const pos = p.row('Longitude');
        if (reason === 'fillers') {
            const empty = p.run('EMPTY_LINK_STATS');
            p.send(empty);
            assert.ok(!pos.classList.contains('stale'));
            p.send(empty);
        } else if (reason === 'silence') p.advance(2000);
        else {
            p.close();
            p.connect();
        }
        p.link();
        assert.ok(pos.classList.contains('stale'), reason);
        p.gps();
        assert.equal(p.traveled(), 0);
        p.ctx.toggleWebSocket();
        assert.equal(p.get('telemetry-list').children.length, 0);
    }
});

test('System shows chip temperature without duplicating the model', () => {
    const p = page();
    function system(temp) {
        p.ctx.displayDiagnostics({chip_temp_c: temp, uptime_s: 120});
        const card = p.get('diag-list').children.find(box => box.children[0].textContent === 'System');
        return Object.fromEntries(card.children.slice(1).map(row => row.children.map(el => el.textContent)));
    }
    assert.ok(!('Chip model' in system(42)));
    assert.equal(system(42)['Chip temperature'], '42.0 °C');
    assert.equal(system(null)['Chip temperature'], '—');
});

test('poll diagnostics only on the visible tab', async () => {
    const p = page();
    p.ctx.showTab('diagnostics');
    await new Promise(setImmediate);
    assert.equal(p.polls(), 1);
    p.document.hidden = true;
    p.document.listeners.visibilitychange();
    p.advance(1000);
    assert.equal(p.polls(), 1);
    p.document.hidden = false;
    p.document.listeners.visibilitychange();
    await new Promise(setImmediate);
    p.advance(1000);
    assert.equal(p.polls(), 3);
    p.ctx.showTab('settings');
    p.advance(1000);
    assert.equal(p.polls(), 3);
});

test('OTA rejects bootloader and wrong chip, blocks duplicate uploads and requires explicit success', async () => {
    const p = page();
    const requests = [];
    p.ctx.XMLHttpRequest = class {
        constructor() {
            this.upload = {};
        }

        open() {
        }

        send() {
            requests.push(this);
        }
    };
    p.ctx.FormData = class {
        append() {
        }
    };
    p.run('device={chip_id:5}');
    const form = p.get('upload-form');
    const submit = () => form.listeners.submit({
        preventDefault() {
        }, target: form
    });
    p.get('prg').firstElementChild = element();
    const header = new Uint8Array(36);
    header[0] = 0xe9;
    header[12] = 5;
    p.get('file').files = [{
        size: 1024,
        slice: (start, end) => ({arrayBuffer: async () => header.slice(start, end).buffer})
    }];
    await submit();
    assert.equal(requests.length, 0);
    header.set([50, 84, 205, 171], 32);
    header[12] = 9;
    await submit();
    assert.equal(requests.length, 0);
    header[12] = 5;
    await Promise.all([submit(), submit()]);
    assert.equal(requests.length, 1);
    Object.assign(requests[0], {status: 200, responseText: '<html></html>'}).onload();
    assert.ok(p.get('update-status').className.includes('err'));
    await submit();
    Object.assign(requests[1], {status: 200, responseText: 'OK'}).onload();
    assert.equal(p.get('update-btn').disabled, true);
    assert.ok(!p.get('update-status').className.includes('err'));
});
