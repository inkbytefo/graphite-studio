// Release hash and asset list are injected by package_web.py.
const prefix = `graphite:${self.registration.scope}:`;
const version = prefix + '@@VERSION@@';
const assets = @@ASSETS@@;
const urls = new Set(assets.map(path => new URL(path, self.registration.scope).href));
const index = new URL('index.html', self.registration.scope).href;
self.addEventListener('install', event => {
  event.waitUntil(caches.open(version).then(cache =>
    cache.addAll([...urls].map(url => new Request(url, { cache: 'reload' })))));
});
self.addEventListener('activate', event => {
  event.waitUntil((async () => {
    for (const key of await caches.keys()) {
      if (key.startsWith(prefix) && key !== version) await caches.delete(key);
    }
    await self.clients.claim();
  })());
});
self.addEventListener('fetch', event => {
  if (event.request.method !== 'GET') return;
  const url = new URL(event.request.url);
  const navigation = event.request.mode === 'navigate' &&
    (url.href.split('?')[0] === self.registration.scope || url.href.split('?')[0] === index);
  const key = navigation ? index : url.href;
  if (!urls.has(key)) return;
  event.respondWith((async () => {
    const cache = await caches.open(version);
    return (await cache.match(key)) || fetch(event.request);
  })());
});
