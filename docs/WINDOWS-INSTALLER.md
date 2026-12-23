# Windows · Instalador MSI

El instalador interactivo usa la ventana nativa de jpackage/WiX para ofrecer dos casillas independientes: **escritorio** y **menú Inicio**. Es posible escoger ninguna, una o las dos. Los accesos apuntan al mismo ejecutable y no llevan la versión en el nombre. El registro normal del producto en Aplicaciones instaladas de Windows es independiente de las casillas.

Se conserva el UpgradeCode de la versión 1.0.1 (9eede1c0-bd58-3bb0-94cc-4861398e39c6). Antes de firmar, la tarea de empaquetado guarda las preferencias de instalación usando tablas estándar MSI: el registro se consulta antes de retirar la versión anterior y se aplican las elecciones del nuevo diálogo, o las anteriores en una actualización silenciosa. Los productos anteriores que no guardaban preferencias comienzan con los valores recomendados; no se infiere la elección desde accesos personales creados a mano.

- Construir con JDK 21 en Windows: `gradlew.bat :desktopApp:packageMsi`.
- Verificar el instalador **sin ejecutarlo**: `powershell -NoProfile -File tools/windows/shortcut_preferences.ps1 -Msi "<ruta al MSI>" -VerifyOnly`. La comprobación lee las tablas de Windows Installer; no registra el programa en el sistema ni crea accesos directos.
- Firmar **después** de personalizar. El script rechaza modificar MSI firmados.
- La prueba visual y las actualizaciones completas con las cuatro combinaciones de casillas deben hacerse en un equipo o VM de ensayo, no en el PC habitual del usuario.
