# Tekrarlanabilir kalite hattı (A10)

[Graphite CI](../.github/workflows/ci.yml) push ve pull request tetikleyicileri içerir. İş akışı, yalnız geliştirme dalındayken `workflow_dispatch` varsayılan dal koşulunu sağlamaz. Editör ile ajan aynı Release kaynak ağacından derlenir. CMake depodaki sürüm etiketleriyle C++ bağımlılıklarını, [CI gereksinimleri](../ci/requirements.txt) Python araçlarının sürümlerini belirler.

| İş | Derleme ve zorunlu testler |
| --- | --- |
| Linux | Ubuntu 24.04 x64, Ninja, C++20; `editor-core`, `project-integrity`, `editor-opengl`, `agent-protocol`. Xvfb ve Mesa llvmpipe kullanılır. OpenGL 4.5 bağlamı yoksa bu iş başarısız olur; testin 77 ile çıkması kabul edilmez. |
| Windows | Windows Server 2025, Visual Studio 2022 x64; `editor-core`, `project-integrity` ve `agent-protocol`. Donanımsal OpenGL, kurulum ve RTX 3060 ölçümü bu işin doğruladığı alanlar değildir; A08 koşusu ayrıdır. |

`agent-protocol` aynı çalıştırılabilir dosyanın JSONL ve MCP stdio girişlerini sınar. Linux'ta `editor-opengl` asimetrik desenle birleştirme yönünü, kırpma ve dönüşümü, ton ayarlarını, grup maskesini ve canlı ajan incelemesini farklı senaryolarda sınar. `project-integrity` sekiz bozuk GSP örneğini geçerli bir küçük projeden üretir. Ayrı süreç, kısmi dosyayı yazıp yayımlamadan aniden çıkar; test eski kontrol noktasının bayt düzeyinde değişmediğini ve kurtarmanın orijinal piksel ve kırpma bilgilerini koruyan kaydedilmemiş bir kopya açtığını doğrular. Bu, güç kaybı veya masaüstünün otomatik kaydetme zamanlayıcısına ilişkin bir iddia değildir.

## Linux'ta CI adımlarını çalıştır

Ubuntu/Debian'da CMake, C++20 araç takımı, Python 3.12, Git ve şu sistem paketleri gerekir:

```sh
sudo apt-get install ninja-build libx11-dev libxrandr-dev libxinerama-dev \
  libxcursor-dev libxi-dev libgl1-mesa-dri mesa-utils xvfb xauth \
  libatk-bridge2.0-dev at-spi2-core gir1.2-atspi-2.0 python3-gi dbus-daemon xdotool
python -m pip install --requirement ci/requirements.txt
bash ci/linux.sh build build
bash ci/linux.sh test build
xvfb-run -a -s '-screen 0 1440x920x24 +extension GLX' \
  dbus-run-session -- bash ci/linux-atspi.sh build
```

Native Linux adımı gerçek pencereyi ayrı Xvfb/D-Bus oturumunda açıp AT-SPI kontrol ağacı, roller, odak ve aktivasyonu doğrular. Orca ile konuşma metni ayrıca yerel kabul kaydındadır; hosted adım ses aygıtına bağlı değildir.

## Windows'ta CI adımlarını çalıştır

Visual Studio 2022'de **Desktop development with C++** iş yükü, CMake, Python 3.12 ve Git gerekir. PowerShell:

```powershell
python -m pip install --requirement ci/requirements.txt
$pythonPath = (Get-Command python).Source
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON -DGRAPHITE_BUILD_AGENT=ON "-DPython_EXECUTABLE=$pythonPath" "-DPython3_EXECUTABLE=$pythonPath"
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure --no-tests=error -E '^editor-opengl$'
```

Windows'taki OpenGL 4.5 testini yerel sürücüyle zorunlu çalıştırmak için CMake'i `-DGRAPHITE_REQUIRE_OPENGL_TESTS=ON` ile yapılandırıp `ctest --test-dir build -C Release --output-on-failure --no-tests=error -R '^editor-opengl$'` çalıştır. Yazılımsal Mesa sonucu fiziksel GPU ölçümü yerine geçmez.

Resmî referanslar: [GitHub runner etiketleri](https://docs.github.com/en/actions/how-tos/write-workflows/choose-where-workflows-run/choose-the-runner-for-a-job), [Windows Server 2025 imajı](https://github.com/actions/runner-images/blob/main/images/windows/Windows2025-Readme.md), [CTest atlama kodu](https://cmake.org/cmake/help/latest/prop_test/SKIP_RETURN_CODE.html).

## GitHub sunucu kabulü

Push, işleri oluşturuyor. [0d4411d Graphite CI koşusundaki not](https://github.com/inkbytefo/graphite-studio/actions/runs/46934500373#annotations) hesap faturalandırma kilidi nedeniyle Linux ve Windows işlerinin başlatılmadığını bildiriyor. Bu bir derleme/test hatası değil; yerel koşu bunun yerine GitHub başarısı sayılmaz. Kilit kalktığında en güncel geliştirme dalı commit’ini açıp yalnızca Linux işini yeniden çalıştır. Linux ve Windows GitHub kabulü kullanıcı kararıyla ertelendi; Faz A yerel doğrulamayla kapatıldı.
