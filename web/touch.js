/* On-screen keys for phones and tablets. After web/touch.js of tempest2032
 * (GPL-3.0-only), with arrow keys in place of its steering pad.
 *
 * Every finger holds the keys under it until it lifts, and may slide from one
 * key to another. */
var touchControls = (() => {
	const FIRE_KEYS = 4 | 8 | 16, UP = 32, DOWN = 64, LEFT = 1, RIGHT = 2;
	const root = document.getElementById('touch');
	const arrows = document.getElementById('arrows');
	const canvas = document.getElementById('canvas');
	const keys = [...root.querySelectorAll('.key')];
	const fingers = new Map(); /* pointer id: { buttons, steers } */
	let send = null, menu = true, held = 0;

	const show = (on) => document.body.classList.toggle('touch', on);

	function update() {
		let now = 0;
		for (const finger of fingers.values()) now |= finger.buttons;
		if (now === held) return;
		if (now & ~held) try { navigator.vibrate?.(4); } catch { /* not allowed here */ }
		held = now;
		for (const key of keys) key.classList.toggle('held', !!(held & key.dataset.button));
		if (send) send(held);
	}

	function release() {
		fingers.clear();
		update();
	}

	/* The arrow nearest to the finger, even beyond the keys. Between two arrows
	 * both are held, except in menus. */
	function arrowsAt(x, y) {
		const box = arrows.getBoundingClientRect();
		const dx = (x - box.left) / box.width - 0.5, dy = (y - box.top) / box.height - 0.5;
		const across = Math.abs(dx), down = Math.abs(dy);
		const h = dx < 0 ? LEFT : RIGHT, v = dy < 0 ? UP : DOWN;
		if (Math.max(across, down) < 0.08) return 0;
		if (!menu && Math.min(across, down) > 1 / 6) return h | v;
		return across > down ? h : v;
	}

	function keyAt(x, y) {
		const key = document.elementFromPoint(x, y)?.closest('.key');
		return key ? Number(key.dataset.button) : 0;
	}

	root.addEventListener('pointerdown', (e) => {
		if (!send || e.button !== 0) return;
		const steers = arrows.contains(e.target);
		const buttons = steers ? arrowsAt(e.clientX, e.clientY) : keyAt(e.clientX, e.clientY);
		if (!steers && !buttons) return;
		e.preventDefault();
		root.setPointerCapture(e.pointerId);
		fingers.set(e.pointerId, { buttons, steers });
		update();
	});
	root.addEventListener('pointermove', (e) => {
		const finger = fingers.get(e.pointerId);
		if (!finger) return;
		if (finger.steers) {
			finger.buttons = arrowsAt(e.clientX, e.clientY);
		} else if (finger.buttons & FIRE_KEYS) {
			/* Between the keys, the last one stays held. */
			finger.buttons = keyAt(e.clientX, e.clientY) & FIRE_KEYS || finger.buttons;
		}
		update();
	});
	for (const type of ['pointerup', 'pointercancel', 'lostpointercapture'])
		root.addEventListener(type, (e) => {
			fingers.delete(e.pointerId);
			update();
		});
	root.addEventListener('contextmenu', (e) => e.preventDefault());
	/* iOS would still zoom or select on repeated taps. */
	root.addEventListener('touchstart', (e) => e.preventDefault(), { passive: false });
	window.addEventListener('blur', release);
	document.addEventListener('visibilitychange', release);

	/* Shown on phones and tablets, and elsewhere from the first touch on. A real
	 * keyboard hides them. */
	window.addEventListener('pointerdown', (e) => {
		if (send && e.pointerType === 'touch') show(true);
	}, true);
	window.addEventListener('keydown', (e) => {
		if (!e.isTrusted || e.keyCode === 229) return; /* 229: an on-screen keyboard */
		release();
		show(false);
	});

	/* The game only looks at its size when the window changes, but the keys and a
	 * turned phone change the canvas too. */
	new ResizeObserver(() => window.dispatchEvent(new Event('resize'))).observe(canvas);

	return {
		start(callback) {
			send = callback;
			show(matchMedia('(pointer: coarse)').matches);
		},
		stop() {
			release();
			send = null;
			show(false);
		},
		setMenu(on) {
			menu = on;
			document.body.classList.toggle('menu', on);
			document.getElementById('fire').textContent = on ? 'OK' : 'Fire';
			document.getElementById('jump').textContent = on ? 'Back' : 'Jump';
		},
	};
})();
