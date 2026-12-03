# Graphite Web v5
1. Isolate v5 from v4. Add a failing browser acceptance test.
2. Compile the existing document, GSP/SVG codecs, history and brush to single-threaded Wasm. Expose a narrow editor-session API; never reinterpret GSP in JS.
3. Add a responsive editor shell, Canvas 2D rendering, Pointer Events, project file actions and local recovery. Reject project features that cannot be faithfully presented.
4. Package an installable PWA using relative URLs and a versioned offline cache. Add a CI build and test matrix. Leave desktop targets and earlier branches alone.
5. Verify with the real editor in Chromium, Firefox and WebKit where available, including touch, GSP round trip, edit/undo, export and offline reopen. Distinguish simulated screens from physical iOS/Android installation.
