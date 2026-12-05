# Third-party notices

KTune is proprietary software (see [LICENSE](LICENSE)). It links dynamically to the third-party components
below, which are **not** included in this repository or in KTune's packages: they are installed
from your Linux distribution or from PyPI, and remain under their own licenses. The KTune license
does not change the rights those licenses grant for those components.

| Component | License | Source and license text |
| --- | --- | --- |
| Qt 6 (Core, Gui, Widgets, Qml, Quick, QuickControls2, Concurrent, Network) | LGPL-3.0-only | <https://www.qt.io/licensing/open-source-lgpl-obligations> |
| KDE Frameworks 6 (CoreAddons, Config, I18n, Notifications, DBusAddons, ColorScheme, Crash, IconThemes) | LGPL-2.0-only OR LGPL-3.0-only (some files LGPL-2.0-or-later) | <https://develop.kde.org/products/frameworks/> |
| Kirigami | LGPL-2.0-only OR LGPL-3.0-only | <https://invent.kde.org/frameworks/kirigami> |
| Kirigami Addons (FormCard, StatefulApp) | LGPL-2.0-or-later / LGPL-2.1-or-later for the parts used (see note below) | <https://invent.kde.org/libraries/kirigami-addons> |

**Your rights under the LGPL.** The components above under the GNU Lesser General Public License
are used as shared libraries, unmodified. You may replace them with other compatible versions,
including versions you have modified, and the KTune license does not forbid the reverse engineering
needed to debug such modifications. The full license texts come with each component in your
distribution (usually under `/usr/share/licenses/`) and are also available at
<https://www.gnu.org/licenses/lgpl-3.0.html> and <https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html>.

**Note on Kirigami Addons.** A few files of Kirigami Addons are under GPL-2.0-or-later: `RadioSelector`, `FormRadioSelectorDelegate` and `ConfigMobilePage`. KTune does not use them; using them would require KTune to be distributed under the GPL.

KTune runs system tools as separate programs (for example `journalctl`, `paccache`, `flatpak`, `fstrim`, `balooctl6`); they are not included with KTune and keep their own licenses.
