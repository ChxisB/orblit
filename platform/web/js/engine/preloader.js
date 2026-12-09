const Preloader = /** @constructor */ function () { // eslint-disable-line no-unused-vars
	// The exporter writes the wasm and the pack as gzip. Neither format starts with these two bytes, so
	// a host that already inflated the file in transit passes through untouched.
	function isGzip(chunk) {
		return !!chunk && chunk.length > 1 && chunk[0] === 0x1f && chunk[1] === 0x8b;
	}

	function getTrackedResponse(response, load_status, unpack) {
		const reader = response.body.getReader();
		function onloadprogress(controller, result) {
			if (load_status.done) {
				return Promise.resolve();
			}
			if (result.value) {
				controller.enqueue(result.value);
				load_status.loaded += result.value.length;
			}
			if (!result.done) {
				return reader.read().then(onloadprogress.bind(null, controller));
			}
			load_status.done = true;
			return Promise.resolve();
		}
		return reader.read().then(function (first) {
			const packed = unpack && isGzip(first.value);
			if (packed && typeof DecompressionStream === 'undefined') {
				return Promise.reject(new Error('This browser cannot decompress the download. Export with Compress Download off.'));
			}
			const tracked = new ReadableStream({
				start: function (controller) {
					onloadprogress(controller, first).then(function () {
						controller.close();
					});
				},
			});
			// The progress counts the bytes that cross the network, which is what the file size table holds.
			const body = packed ? tracked.pipeThrough(new DecompressionStream('gzip')) : tracked;
			return new Response(body, { headers: response.headers });
		});
	}

	function loadFetch(file, tracker, fileSize, raw, unpack) {
		tracker[file] = {
			total: fileSize || 0,
			loaded: 0,
			done: false,
		};
		return fetch(file).then(function (response) {
			if (!response.ok) {
				return Promise.reject(new Error(`Failed loading file '${file}'`));
			}
			return getTrackedResponse(response, tracker[file], unpack).then(function (tr) {
				return raw ? tr : tr.arrayBuffer();
			});
		});
	}

	function retry(func, attempts = 1) {
		function onerror(err) {
			if (attempts <= 1) {
				return Promise.reject(err);
			}
			return new Promise(function (resolve, reject) {
				setTimeout(function () {
					retry(func, attempts - 1).then(resolve).catch(reject);
				}, 1000);
			});
		}
		return func().catch(onerror);
	}

	const DOWNLOAD_ATTEMPTS_MAX = 4;
	const loadingFiles = {};
	const lastProgress = { loaded: 0, total: 0 };
	let progressFunc = null;

	const animateProgress = function () {
		let loaded = 0;
		let total = 0;
		let totalIsValid = true;
		let progressIsFinal = true;

		Object.keys(loadingFiles).forEach(function (file) {
			const stat = loadingFiles[file];
			if (!stat.done) {
				progressIsFinal = false;
			}
			if (!totalIsValid || stat.total === 0) {
				totalIsValid = false;
				total = 0;
			} else {
				total += stat.total;
			}
			loaded += stat.loaded;
		});
		if (loaded !== lastProgress.loaded || total !== lastProgress.total) {
			lastProgress.loaded = loaded;
			lastProgress.total = total;
			if (typeof progressFunc === 'function') {
				progressFunc(loaded, total);
			}
		}
		if (!progressIsFinal) {
			requestAnimationFrame(animateProgress);
		}
	};

	this.animateProgress = animateProgress;

	this.setProgressFunc = function (callback) {
		progressFunc = callback;
	};

	this.loadPromise = function (file, fileSize, raw = false, unpack = false) {
		return retry(loadFetch.bind(null, file, loadingFiles, fileSize, raw, unpack), DOWNLOAD_ATTEMPTS_MAX);
	};

	this.preloadedFiles = [];
	this.preload = function (pathOrBuffer, destPath, fileSize, unpack = false) {
		let buffer = null;
		if (typeof pathOrBuffer === 'string') {
			const me = this;
			return this.loadPromise(pathOrBuffer, fileSize, false, unpack).then(function (buf) {
				me.preloadedFiles.push({
					path: destPath || pathOrBuffer,
					buffer: buf,
				});
				return Promise.resolve();
			});
		} else if (pathOrBuffer instanceof ArrayBuffer) {
			buffer = new Uint8Array(pathOrBuffer);
		} else if (ArrayBuffer.isView(pathOrBuffer)) {
			buffer = new Uint8Array(pathOrBuffer.buffer);
		}
		if (buffer) {
			this.preloadedFiles.push({
				path: destPath,
				buffer: pathOrBuffer,
			});
			return Promise.resolve();
		}
		return Promise.reject(new Error('Invalid object for preloading'));
	};
};
