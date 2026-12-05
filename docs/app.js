(function () {
  const root = document.documentElement;
  const themeBtn = document.getElementById("themeToggle");
  const themeLabel = document.getElementById("themeLabel");
  const sunIcon = document.getElementById("themeIconSun");
  const moonIcon = document.getElementById("themeIconMoon");
  const langBtn = document.getElementById("langToggle");
  const langLabel = document.getElementById("langLabel");

  const previewImg = document.getElementById("previewImage");
  const lightbox = document.getElementById("lightbox");
  const lightboxImg = document.getElementById("lightboxImg");
  const lightboxClose = document.getElementById("lightboxClose");

  // English comes from the page itself; these are the texts that are not in
  // the markup, plus the Portuguese translation.
  const extra = {
    en: {
      themeLight: "Light",
      themeDark: "Dark",
      btnCopied: "Copied"
    },
    pt: {
      themeLight: "Claro",
      themeDark: "Escuro",
      btnCopied: "Copiado"
    }
  };

  const pt = {
    panelBadge: "KDE Plasma 6",
    navFeatures: "Recursos",
    navSafety: "Segurança",
    navCompat: "Compatibilidade",
    navInstall: "Instalar",
    navApps: "Mais apps",
    heroKicker: "Aplicativo para KDE Plasma 6 · v1.2.0",
    heroTitle: "Libere espaço e mantenha o KDE Plasma rápido, sem apagar o que importa",
    heroLead: "Uma ferramenta nativa de armazenamento e desempenho, feita com C++20, Qt 6 e Kirigami. Ela encontra o que está errado, explica em linguagem simples e corrige com um clique. Toda alteração pode ser desfeita, e toda limpeza pode ser simulada antes.",
    ctaDownload: "Baixar e Instalar",
    ctaRelease: "Release v1.2.0",
    chipSimulate: "Simule antes de limpar",
    chipLive: "Processos ao vivo",
    chipUndo: "Tudo pode ser desfeito",
    tabOverview: "Visão geral",
    tabCleanup: "Limpeza",
    tabProcesses: "Processos",
    tabStartup: "Inicialização",
    zoomHint: "Clique para ampliar",
    featEyebrow: "Tudo em um só lugar",
    featTitle: "Armazenamento, desempenho e diagnóstico em uma interface Kirigami limpa",
    featSub: "Projetado para parecer parte nativa do Plasma 6, respeitando tema, esquema de cores Breeze, fontes e ícones do seu desktop.",
    f1Title: "Limpeza que Pode Ser Simulada",
    f1Desc: "Caches, logs, cache de pacotes e builds antigos, separados por segurança. Simular mostra exatamente o que seria apagado, movido para a Lixeira ou executado como administrador, sem pedir senha.",
    f2Title: "Lixo & Sobras",
    f2Desc: "Downloads não concluídos, .DS_Store e Thumbs.db, core dumps, backups de editores e pastas deixadas por programas removidos. Tudo vai para a Lixeira e pode ser restaurado.",
    f3Title: "Duplicatas Conferidas",
    f3Desc: "Comparação byte a byte que pula pastas de programas, caches, backups e cofres. O KTune sugere qual cópia fica e confere de novo logo antes de mover qualquer coisa.",
    f4Title: "Processos ao Vivo",
    f4Desc: "CPU, memória e disco por segundo, lidos direto do /proc. A lista pausa com o ponteiro sobre ela, para nenhuma linha fugir do seu clique.",
    f5Title: "Ajustes Reversíveis",
    f5Desc: "Perfil de energia, escalonador sched_ext, swappiness, earlyoom, VA-API nos navegadores e economia de energia do Wi-Fi. Cada alteração é registrada e pode ser desfeita uma a uma.",
    f6Title: "Inicialização & Diagnóstico",
    f6Desc: "Tempo de boot, serviços mais lentos, apps de login, temperaturas, discos, desgaste da bateria, serviços com falha, atalhos quebrados e integridade dos pacotes.",
    safeEyebrow: "Segurança em primeiro lugar",
    safeTitle: "Feito para não apagar o que importa",
    safeSub: "Todo item que o KTune oferece para remover é avaliado antes, e avaliado de novo logo antes de ser tocado.",
    p1Title: "Itens Protegidos Ficam",
    p1Desc: "Pastas principais, <code>.ssh</code> e <code>.gnupg</code>, dados internos do Git, cofres criptografados, repositórios de backup e arquivos em uso <strong>não têm botão de remover</strong>. Perfis de e-mail e navegador, prefixos do Wine e pastas na nuvem pedem cuidado e mostram o motivo.",
    p2Title: "Simule, Depois a Lixeira",
    p2Desc: "Veja a lista exata antes de qualquer coisa acontecer. Lixo, sobras e duplicatas vão para a <strong>Lixeira</strong>, arquivos abertos por algum programa são pulados e um registro em <code>~/.local/share/ktune/clean-logs/</code> lista tudo o que foi removido.",
    p3Title: "Toda Alteração Pode Ser Desfeita",
    p3Desc: "As configurações são salvas antes de mudar e podem ser revertidas uma a uma ou todas de uma vez. Ações administrativas passam pelo <strong>polkit</strong> com prévia do comando, e um snapshot opcional do Snapper é criado antes da limpeza do sistema.",
    scrEyebrow: "Mais telas",
    scrTitle: "Veja de perto",
    scrSub: "Clique em qualquer captura para ampliar. Elas seguem o tema claro ou escuro escolhido no topo.",
    winDisk: "KTune — Uso de disco",
    winTuning: "KTune — Ajustes",
    winDiag: "KTune — Diagnóstico",
    s1Title: "Uso de disco",
    s1Desc: "Os maiores itens, builds antigos, downloads antigos e duplicatas, cada um com avaliação de risco.",
    s2Title: "Ajustes",
    s2Desc: "Perfis e configurações reversíveis, cada um num lugar só.",
    s3Title: "Diagnóstico",
    s3Desc: "Erros desde o boot, atalhos quebrados, integridade dos pacotes e saúde do hardware.",
    compatEyebrow: "Compatibilidade",
    compatTitle: "Feito para o Plasma 6 no Linux",
    cColComponent: "Camada / Integração",
    cColDetails: "Suporte",
    cRowDesktop: "KDE Plasma 6 em Wayland e X11, com Breeze e o seu esquema de cores.",
    cRowDistroLabel: "Distribuições",
    cRowDistroVal: "Pacote pronto para Arch Linux e derivadas atualizadas (CachyOS, EndeavourOS). Outras distribuições podem compilar o código oficial para uso próprio.",
    cRowOptLabel: "Ferramentas opcionais",
    cRowOptVal: "polkit, systemd, NetworkManager, Snapper, <code>scx-scheds</code>, earlyoom, <code>pacman-contrib</code>. Recursos que dependem de uma ferramenta ausente ficam ocultos, nunca quebrados.",
    cRowLangLabel: "Idiomas",
    cRowLangVal: "Inglês e Português do Brasil (<code>pt_BR</code>), 100% traduzidos via KDE <code>ki18n</code>.",
    cRowLicLabel: "Licença",
    cRowLicVal: "Proprietária, de uso gratuito em casa e no trabalho. Não é permitido redistribuir, modificar nem vender.",
    instEyebrow: "Instalação",
    instTitle: "Baixe o KTune para o seu sistema",
    instSub: "Os pacotes são gerados automaticamente no GitHub Actions a cada release, com checksums SHA-256.",
    tabMock: "Testar com segurança",
    tabSource: "Código-fonte (CMake)",
    archNote: "Baixe o pacote e o SHA256SUMS para a mesma pasta, depois confira e instale com o pacman.",
    btnDownloadArch: "Baixar .pkg.tar.zst (v1.2.0)",
    mockTitle: "Modo simulação",
    mockNote: "Abre o KTune com dados de exemplo. Nenhuma ação altera o sistema e a sua pasta pessoal nunca é varrida.",
    srcNote: "A licença permite compilar o código oficial, sem alterações, para uso próprio.",
    btnCopy: "Copiar",
    footLicense: "Proprietário, de uso gratuito",
    footRepo: "Repositório",
    footLicenseLink: "Licença",
    footApps: "Todos os apps",
    footNote: "O KTune é um projeto independente, não feito pelo KDE. KDE® e Plasma® são marcas registradas da KDE e.V."
  };

  // Snapshot of the English texts that ship in the markup.
  const en = {};
  document.querySelectorAll("[data-i18n]").forEach((el) => {
    en[el.getAttribute("data-i18n")] = el.textContent.trim();
  });
  document.querySelectorAll("[data-i18n-html]").forEach((el) => {
    en[el.getAttribute("data-i18n-html")] = el.innerHTML.trim();
  });
  const strings = { en: en, pt: pt };

  let currentLang = "en";
  let currentScreen = "overview";

  function resolvedDark() {
    const mode = root.getAttribute("data-theme");
    if (mode === "dark") return true;
    if (mode === "light") return false;
    return window.matchMedia && window.matchMedia("(prefers-color-scheme: dark)").matches;
  }

  function shotSrc(name) {
    return "screenshots/" + name + (resolvedDark() ? "-dark" : "") + ".png";
  }

  function syncShots() {
    document.querySelectorAll("img[data-shot]").forEach((img) => {
      const src = shotSrc(img.getAttribute("data-shot"));
      if (img.getAttribute("src") !== src) img.setAttribute("src", src);
    });
  }

  function syncThemeUI() {
    const isDark = resolvedDark();
    sunIcon.style.display = isDark ? "block" : "none";
    moonIcon.style.display = isDark ? "none" : "block";
    themeLabel.textContent = isDark ? extra[currentLang].themeLight : extra[currentLang].themeDark;
    syncShots();
  }

  function applyLang(lang) {
    currentLang = lang;
    root.setAttribute("data-lang", lang);
    root.lang = lang === "pt" ? "pt-BR" : "en";
    langLabel.textContent = lang === "pt" ? "EN" : "PT";
    const dict = strings[lang];
    document.querySelectorAll("[data-i18n]").forEach((el) => {
      const key = el.getAttribute("data-i18n");
      if (dict[key] !== undefined) el.textContent = dict[key];
    });
    document.querySelectorAll("[data-i18n-html]").forEach((el) => {
      const key = el.getAttribute("data-i18n-html");
      if (dict[key] !== undefined) el.innerHTML = dict[key];
    });
    syncThemeUI();
  }

  themeBtn.addEventListener("click", () => {
    root.setAttribute("data-theme", resolvedDark() ? "light" : "dark");
    syncThemeUI();
  });

  if (window.matchMedia) {
    window.matchMedia("(prefers-color-scheme: dark)").addEventListener("change", syncThemeUI);
  }

  langBtn.addEventListener("click", () => {
    applyLang(currentLang === "pt" ? "en" : "pt");
  });

  document.querySelectorAll(".win-tab").forEach((btn) => {
    btn.addEventListener("click", () => {
      currentScreen = btn.getAttribute("data-screen");
      document.querySelectorAll(".win-tab").forEach((b) => {
        const active = b === btn;
        b.classList.toggle("active", active);
        b.setAttribute("aria-selected", active ? "true" : "false");
      });
      previewImg.setAttribute("data-shot", currentScreen);
      syncShots();
    });
  });

  document.querySelectorAll(".inst-tab").forEach((btn) => {
    btn.addEventListener("click", () => {
      const target = btn.getAttribute("data-install");
      document.querySelectorAll(".inst-tab").forEach((b) => {
        const active = b === btn;
        b.classList.toggle("active", active);
        b.setAttribute("aria-selected", active ? "true" : "false");
      });
      document.querySelectorAll(".install-pane").forEach((pane) => {
        pane.classList.toggle("active", pane.id === "pane-" + target);
      });
    });
  });

  document.querySelectorAll(".copy-btn").forEach((btn) => {
    btn.addEventListener("click", async () => {
      const codeEl = document.getElementById(btn.getAttribute("data-copy"));
      if (!codeEl) return;
      try {
        await navigator.clipboard.writeText(codeEl.textContent.trim());
        btn.textContent = extra[currentLang].btnCopied;
        setTimeout(() => {
          btn.textContent = strings[currentLang].btnCopy;
        }, 1600);
      } catch (_) {}
    });
  });

  document.querySelectorAll(".viewport-zoom").forEach((btn) => {
    btn.addEventListener("click", () => {
      const img = btn.querySelector("img");
      lightboxImg.src = img.src;
      lightboxImg.alt = img.alt;
      lightbox.hidden = false;
    });
  });

  lightboxClose.addEventListener("click", () => {
    lightbox.hidden = true;
  });

  lightbox.addEventListener("click", (e) => {
    if (e.target === lightbox) lightbox.hidden = true;
  });

  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && !lightbox.hidden) lightbox.hidden = true;
  });

  const preferred = (navigator.languages && navigator.languages[0]) || navigator.language || "en";
  applyLang(preferred.toLowerCase().startsWith("pt") ? "pt" : "en");
})();
