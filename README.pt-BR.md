<div align="center">
  <img src="data/io.github.marleys439.ktune.svg" width="96" height="96" alt="Ícone do KTune" />
  <h1>KTune</h1>
  <p><strong>Libere espaço, ajuste o desempenho e corrija o que deixa o KDE Plasma lento</strong></p>
  <p>
    <a href="https://github.com/MarleyS439/ktune/actions/workflows/ci.yml"><img src="https://github.com/MarleyS439/ktune/actions/workflows/ci.yml/badge.svg" alt="CI" /></a>
    <a href="https://github.com/MarleyS439/ktune/releases/latest"><img src="https://img.shields.io/github/v/release/MarleyS439/ktune" alt="Versão mais recente" /></a>
  </p>
  <p>
    <a href="https://marleys439.github.io/ktune/"><strong>Site</strong></a> ·
    <a href="https://github.com/MarleyS439/ktune/releases/latest"><strong>Baixar</strong></a> ·
    <a href="README.md">English</a>
  </p>
</div>

---

Aplicativo desktop nativo para **KDE Plasma 6** (**C++20 / Qt 6 / Kirigami / Breeze**) para **otimizar armazenamento e desempenho**, com **diagnóstico e correção rápida**. Toda alteração no sistema é registrada e pode ser revertida.

## Capturas de tela

<p align="center">
  <img src="docs/screenshots/overview.png" width="49%" alt="Visão geral" />
  <img src="docs/screenshots/cleanup.png" width="49%" alt="Limpeza" />
  <img src="docs/screenshots/disk-usage.png" width="49%" alt="Uso de disco" />
  <img src="docs/screenshots/processes-dark.png" width="49%" alt="Processos ao vivo" />
</p>

## Instalar
Baixe a versão mais recente na página de [releases](https://github.com/MarleyS439/ktune/releases/latest). Para Arch Linux e derivadas atualizadas (CachyOS, EndeavourOS), use o pacote `.pkg.tar.zst`:

```bash
sha256sum -c SHA256SUMS --ignore-missing
sudo pacman -U ktune-*-x86_64.pkg.tar.zst
```

Para outras distribuições, compile a partir do código (veja [Compilar, Instalar e Testar](#compilar-instalar-e-testar-com-segurança)). O KTune precisa de KDE Plasma 6 com KDE Frameworks 6.18 ou mais novo.

## Seções
1. **Visão geral:** o que está errado agora e como corrigir. Nota de saúde, quatro sinais vitais (disco, memória, CPU, inicialização) e a lista de problemas encontrados, cada um com um botão **Corrigir** ou **Ver detalhes**. Os checks se adaptam ao hardware: sem Wi-Fi, sem SSD ou sem sched_ext, os checks correspondentes não aparecem e não afetam a nota.
2. **Armazenamento:**
   * *Limpeza:* caches e alvos classificados (Seguros / Desenvolvimento / Revisar antes / Lixo e sobras), com snapshot Snapper opcional criado **antes** de qualquer remoção. **Simular** mostra a lista exata do que seria apagado, movido para a Lixeira ou executado como administrador, sem alterar nada e sem pedir senha.
     * *Lixeira:* só o que está lá há mais de 30 dias vem marcado; o que foi apagado recentemente aparece à parte, como "Revisar antes".
     * *Lixo:* downloads não concluídos (`.part`, `.crdownload`), arquivos do macOS/Windows (`.DS_Store`, `Thumbs.db`, AppleDouble `._*` conferido pela assinatura), restos de travamento (core dumps ELF, `hs_err_pid*.log`) e arquivos de backup/swap de editores. Cada tipo exige uma idade mínima e vai para a **Lixeira**, não é apagado.
     * *Sobras de programas removidos:* pastas em `~/.config`, `~/.local/share`, `~/.cache`, pastas ocultas da home e `~/.var/app` que não correspondem a nenhum pacote, executável, atalho `.desktop` ou Flatpak instalado, sem alteração há 14 dias. Vêm desmarcadas e vão para a Lixeira.
     * Cada caminho é conferido de novo logo antes da remoção (arquivos abertos por algum programa são pulados) e a lista do que foi removido fica em `~/.local/share/ktune/clean-logs/`.
   * *Uso de disco:* partições, 30 maiores itens, builds antigos, downloads com mais de 60 dias e duplicatas (hard links não contam como duplicata).
     * Cada item recebe uma avaliação de risco: pastas principais, chaves (`.ssh`, `.gnupg`), dados internos do Git, cofres criptografados, repositórios de backup (bup/Kup, borg, restic), arquivos em uso e o que já está na Lixeira são **protegidos** e não têm botão de remover. Perfis de e-mail/navegador, prefixos do Wine, Steam, pastas na nuvem e arquivos dentro de projetos Git pedem **cuidado** e mostram o motivo. Pastas têm o botão *Ver o que tem dentro*.
     * *Builds antigos:* `build`, `dist`, `target` etc. só contam quando a pasta-mãe é um projeto do tipo certo (`CMakeLists.txt`, `package.json`, `Cargo.toml`…) e o Git não rastreia nada dentro; a idade considera o arquivo mais recente lá dentro. Ambientes Python (`.venv` com `pyvenv.cfg`) aparecem identificados.
     * *Duplicatas:* compara conteúdo byte a byte, pulando pastas de programas, caches, builds, Lixeira, backups e cofres. A cópia que fica é sugerida pelo local (pasta pessoal > Downloads/temporários), pelo nome (`(1)`, `cópia`, `backup`, `~`) e pela data, e pode ser trocada. As cópias marcadas são comparadas de novo com a que fica antes de irem para a Lixeira, e dá para simular antes.
3. **Desempenho:**
   * *Ajustes:* perfis reversíveis, perfil de energia, escalonador sched_ext, swappiness, earlyoom, exclusões do Baloo, VA-API nos navegadores e economia de energia do Wi-Fi. Cada ajuste aparece num lugar só.
   * *Processos:* lista **ao vivo** (1, 2 ou 5 s), lida direto do `/proc`: CPU e disco por segundo medidos entre duas leituras, como fatia do processador inteiro, com totais de CPU, memória e processos. A atualização pausa sozinha com o ponteiro sobre a lista, com um diálogo aberto, com a janela minimizada ou fora da página; há também um botão de pausa. Encerramento seguro.
4. **Inicialização:** tempo de boot, serviços mais lentos, espera pela rede no boot, apps de login e serviços.
5. **Diagnóstico:**
   * *Saúde do sistema:* temperatura e clock da CPU, sensores, discos, desgaste da bateria, serviços com falha, erros do boot, atalhos quebrados e integridade dos pacotes (`pacman -Qk`). O inventário completo de hardware fica a cargo do KInfoCenter.
   * *Histórico e automação:* diário de alterações com reversão individual ou total, e limpeza automática semanal (timer `systemd --user`).

## Filtros nas listas
Todas as listas têm campo de pesquisa (`Ctrl+F`; `Esc` limpa), que ignora acentos e maiúsculas e aceita várias palavras. Conforme a lista, há também categorias com a contagem de itens, filtros de tamanho ou de estado e ordenação:

| Lista | Filtrar por | Ordenar por |
| --- | --- | --- |
| Limpeza | Seguros, Desenvolvimento, Revisar antes, Lixo e sobras, Pede senha, Selecionados | tamanho, nome |
| Uso do disco | Pastas, Arquivos, tamanho mínimo | tamanho, idade, nome |
| Duplicados | tamanho mínimo (na busca e na lista), pastas ocultas | espaço a liberar, nome |
| Processos | Usando a CPU, Podem ser encerrados, Protegidos | memória, CPU, disco agora, disco no total, nome |
| Inicialização | Aplicativos da sessão, Serviços do sistema, Serviços do usuário, estado | memória, tempo ao iniciar, nome |
| Diagnóstico | Serviços com falha, Erros registrados; Atalhos, Links; pacotes (só pesquisa) | — |
| Histórico | Ativas, Desfeitas; Limpezas, Perfis | — |

## Arquitetura e separação de privilégios
1. **Interface (`src/app/qml/` + `TuneController`):** roda sem privilégios. Ações que alteram o sistema não podem rodar em paralelo.
2. **Coleta e automação (`src/core/`):** leituras de `/proc`, `/sys`, `lsblk`, `systemctl`, `systemd-analyze` etc. em espaço de usuário, com `LC_ALL=C` nos comandos cuja saída é interpretada.
3. **Elevação explícita via `polkit` (`pkexec`):** só ações administrativas reais pedem autenticação, com prévia do comando. O estado anterior é salvo em `~/.local/share/ktune/os_history.json` antes de cada alteração.
4. **Guarda de caminhos (`src/core/pathguard.*`):** toda remoção oferecida pela interface passa por uma avaliação (protegido / cuidado / livre) com o motivo em texto; ela é refeita logo antes de mover ou apagar, incluindo a checagem de arquivos abertos em `/proc/<pid>/fd`. Lixo e sobras ficam em `src/core/junkscanner.*`.

**Modo simulação (`--mock`):** dados sintéticos; nenhuma ação altera o sistema e a home real nunca é varrida. Para simular uma limpeza com os dados reais, use o botão **Simular** na própria página.

## Dependências Principais
* **Build:** CMake >= 3.22, Extra CMake Modules (ECM >= 6.18), compilador C++20, `gettext`.
* **Qt / KDE:** Qt >= 6.6 (`Core`, `Gui`, `Widgets`, `Qml`, `Quick`, `QuickControls2`, `Concurrent`, `Network`, `Test`), KDE Frameworks >= 6.18 (`CoreAddons`, `Config`, `I18n`, `Notifications`, `DBusAddons`, `ColorScheme`, `Crash`, `IconThemes`, `Kirigami`), `KF6KirigamiAddons >= 1.4`.
* **Runtime opcional (fallback seguro quando ausente):** `polkit`, `systemd`, `NetworkManager`, `libva-utils` (`vainfo`), `mesa-utils` (`glxinfo`), `vulkan-tools` (`vulkaninfo`), `usbutils`, `pciutils`, `scx-scheds` (`scxctl`), `snapper`, `pacman-contrib` (`paccache`).

## Integração contínua
* **CI** (`.github/workflows/ci.yml`): em cada push e pull request, compila num contêiner Arch Linux, roda os testes (`QT_QPA_PLATFORM=offscreen`), valida o metainfo, o atalho `.desktop` e as traduções, e confere a licença declarada em cada arquivo.
* **Release** (`.github/workflows/release.yml`): ao enviar uma tag `vX.Y.Z`, confere se a versão bate em `CMakeLists.txt`, `PKGBUILD` e metainfo, gera o pacote Arch a partir do conteúdo da tag com o `packaging/PKGBUILD` e publica o pacote e o `SHA256SUMS` na release. As notas vêm de `.github/release-notes/vX.Y.Z.md` quando o arquivo existe.
* **Site** (`docs/`): publicado pelo GitHub Pages em <https://marleys439.github.io/ktune/>.

Para lançar uma versão: atualize a versão nos três arquivos, escreva as notas, faça o commit e rode `git tag -a vX.Y.Z -m "KTune X.Y.Z" && git push origin main vX.Y.Z`.

## Compilar, Instalar e Testar com Segurança
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build -j
ctest --test-dir build --output-on-failure
cmake --install build
```

A licença permite compilar o código oficial, sem alterações, para uso próprio.

Para testar a interface com segurança sem alterar nada no host:
```bash
ktune --mock
```

As capturas em `docs/screenshots/` são geradas a partir dos dados de exemplo, em Breeze claro e escuro, com `tools/screenshots.sh`.

## Licença
Copyright © 2026 MarleyS439. Todos os direitos reservados.

O KTune é **software proprietário**. Qualquer pessoa ou empresa pode baixar as releases oficiais, instalar e usar de graça, em quantos computadores quiser. **Não** é permitido redistribuir (inclusive em AUR, Flathub ou lojas), vender, modificar, criar versões derivadas ou reaproveitar o código em outros projetos sem autorização por escrito. O código-fonte está público apenas para consulta e verificação de segurança. Os termos completos estão em [LICENSE](LICENSE); para pedir outras autorizações, abra uma issue.

As versões 1.1.0 e 1.2.0 foram publicadas primeiro sob a GNU GPL, versão 3, até 5 de dezembro de 2026, e as cópias dessas versões obtidas sob ela continuam sob a GPL. A partir da próxima versão, o KTune é software proprietário.

As bibliotecas de terceiros usadas pelo KTune (Qt, KDE Frameworks) continuam sob as próprias licenças. Veja [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
