export function openRecovery() {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open(`graphite-web:${new URL('./', location.href).pathname}`, 1);
    request.onupgradeneeded = () => request.result.createObjectStore('drafts');
    request.onerror = () => reject(request.error);
    request.onsuccess = () => resolve(request.result);
    request.onblocked = () => reject(new Error('Close other Graphite windows.'));
  });
}
export function readDraft(db) {
  return new Promise((resolve, reject) => {
    const request = db.transaction('drafts').objectStore('drafts').get('latest');
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
}
export function writeDraft(db, bytes) {
  return new Promise((resolve, reject) => {
    const tx = db.transaction('drafts', 'readwrite');
    tx.oncomplete = () => resolve();
    tx.onabort = () => reject(tx.error || new Error('Storage write canceled.'));
    tx.objectStore('drafts').put(bytes, 'latest');
  });
}
