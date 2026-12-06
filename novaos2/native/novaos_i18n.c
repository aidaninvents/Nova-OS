/*
 * novaos_i18n.c - Full localization & keyboard layout tables for Nova OS 2.00 Beta 5.
 */
#include "novaos_i18n.h"
#include <string.h>

static const NovaKbLayout g_kb_layouts[] = {
    {"us", "US - English (QWERTY)"},
    {"it", "IT - Italiano (QWERTY)"},
    {"es", "ES - Español (QWERTY)"},
    {"latam", "LATAM - Español Latinoamérica"},
    {"gb", "UK - English (British)"},
    {"fr", "FR - Français (AZERTY)"},
    {"de", "DE - Deutsch (QWERTZ)"},
    {"pt", "PT - Português"},
    {"br", "BR - Português (Brasil)"},
    {"jp", "JP - 日本語 (Japanese)"},
};

const NovaKbLayout *novaos_kb_layouts(int *count_out) {
    if (count_out) *count_out = (int)(sizeof(g_kb_layouts) / sizeof(g_kb_layouts[0]));
    return g_kb_layouts;
}

const char *novaos_default_kb_for_lang(const char *lang) {
    if (!lang) return "us";
    if (strncmp(lang, "it", 2) == 0) return "it";
    if (strncmp(lang, "es", 2) == 0) return "es";
    if (strncmp(lang, "fr", 2) == 0) return "fr";
    if (strncmp(lang, "de", 2) == 0) return "de";
    if (strncmp(lang, "ja", 2) == 0) return "jp";
    return "us";
}

typedef struct {
    const char *key;
    const char *en;
    const char *it;
    const char *es;
    const char *fr;
    const char *de;
    const char *ja;
} TrRow;

static const TrRow g_tr[] = {
    /* Setup Wizard */
    {"setup_win_title", "Nova OS 2.00 Setup", "Installazione di Nova OS 2.00", "Configuración de Nova OS 2.00", "Installation de Nova OS 2.00", "Nova OS 2.00 Einrichtung", "Nova OS 2.00 セットアップ"},
    {"lang_title", "Language to install:", "Lingua da installare:", "Idioma que va a instalar:", "Langue à installer :", "Zu installierende Sprache:", "インストールする言語:"},
    {"lang_sub", "Time & currency format: Match selected language", "Formato ora e valuta: corrisponde alla lingua selezionata", "Formato de hora y moneda: coincidir con el idioma", "Format d'heure et de devise : selon la langue", "Zeit- und Währungsformat: Gemäß Sprache", "時刻と通貨の形式: 選択した言語に一致"},
    {"try_live", "Try Live Desktop", "Prova desktop Live", "Probar escritorio en vivo", "Essayer le bureau Live", "Live-Desktop testen", "ライブデスクトップを試す"},
    {"install_now", "Install Now", "Installa ora", "Instalar ahora", "Installer maintenant", "Jetzt installieren", "今すぐインストール"},
    {"back", "Back", "Indietro", "Atrás", "Retour", "Zurück", "戻る"},
    {"next", "Next", "Avanti", "Siguiente", "Suivant", "Weiter", "次へ"},
    {"kb_title", "Select your keyboard layout", "Scegli il layout della tastiera", "Selecciona la distribución del teclado", "Choisissez la disposition du clavier", "Tastaturlayout auswählen", "キーボードレイアウトの選択"},
    {"kb_sub", "Choose your primary keyboard layout and optionally add a second layout.", "Scegli il layout principale della tastiera o aggiungi un secondo layout.", "Elige la distribución principal del teclado y opcionalmente añade una segunda.", "Choisissez votre disposition principale et ajoutez-en une seconde si souhaité.", "Wählen Sie Ihr primäres Tastaturlayout und optional ein zweites.", "メインのキーボードレイアウトとオプションの2つ目のレイアウトを選択してください。"},
    {"kb_primary", "Primary keyboard layout:", "Layout tastiera principale:", "Distribución principal:", "Disposition principale :", "Primäres Layout:", "メインレイアウト:"},
    {"kb_second", "Add a second keyboard layout (Optional):", "Aggiungi un secondo layout di tastiera (opzionale):", "Añadir una segunda distribución (opcional):", "Ajouter une seconde disposition (optionnel) :", "Zweites Tastaturlayout hinzufügen (optional):", "2つ目のキーボードレイアウトを追加 (任意):"},
    {"kb_none", "None (Single layout)", "Nessuno (layout singolo)", "Ninguno (solo uno)", "Aucun (disposition unique)", "Keine (Einzellayout)", "なし (単一レイアウト)"},
    {"kb_hint", "Switch anytime between layouts using Alt+Shift.", "Puoi passare da un layout all'altro in qualsiasi momento con Alt+Maiusc.", "Cambia entre distribuciones en cualquier momento con Alt+Mayús.", "Basculez à tout moment avec Alt+Maj.", "Mit Alt+Umschalt jederzeit wechseln.", "Alt+Shiftでいつでも切り替えられます。"},
    {"key_title", "Activate Nova OS", "Attiva Nova OS", "Activar Nova OS", "Activer Nova OS", "Nova OS aktivieren", "Nova OS のライセンス認証"},
    {"key_sub", "Enter the product key from your disc sleeve, or continue with Quick Install.", "Inserisci il codice Product Key oppure continua con Installazione rapida.", "Introduce la clave de producto o continúa con Instalación rápida.", "Entrez la clé de produit ou continuez avec l'Installation rapide.", "Produktschlüssel eingeben oder mit Schnellinstallation fortfahren.", "プロダクトキーを入力するか、クイックインストールを続行してください。"},
    {"no_key", "I don't have a product key", "Non ho un codice Product Key", "No tengo clave de producto", "Je n'ai pas de clé de produit", "Ich habe keinen Produktschlüssel", "プロダクトキーがありません"},
    {"key_err", "Invalid product key. Enter a valid Home/Pro key or click \"I don't have a product key\".", "Codice Product Key non valido. Inserisci una chiave Home/Pro valida o clicca \"Non ho un codice Product Key\".", "Clave no válida. Introduce una clave Home/Pro válida o haz clic en \"No tengo clave\".", "Clé invalide. Entrez une clé Home/Pro ou cliquez sur \"Je n'ai pas de clé\".", "Ungültiger Schlüssel. Geben Sie einen gültigen Home/Pro-Schlüssel ein.", "無効なプロダクトキーです。"},
    {"ed_title", "Choose your Nova OS edition", "Scegli l'edizione di Nova OS", "Elige tu edición de Nova OS", "Choisissez votre édition", "Nova OS Edition wählen", "エディションの選択"},
    {"ed_home", "Nova OS 2 Home (Core System + App Store .NOSP)", "Nova OS 2 Home (Sistema Base + App Store .NOSP)", "Nova OS 2 Home (Sistema Base + App Store .NOSP)", "Nova OS 2 Home (Système de base + App Store .NOSP)", "Nova OS 2 Home (Basissystem + App Store .NOSP)", "Nova OS 2 Home (コアシステム + App Store .NOSP)"},
    {"ed_pro", "Nova OS 2 Pro (Core Pro + Full App Store .NOSP + Wine64)", "Nova OS 2 Pro (Core Pro + App Store .NOSP completo + Wine64)", "Nova OS 2 Pro (Core Pro + App Store .NOSP completo + Wine64)", "Nova OS 2 Pro (Core Pro + App Store .NOSP complet + Wine64)", "Nova OS 2 Pro (Core Pro + App Store .NOSP + Wine64)", "Nova OS 2 Pro (Core Pro + 全 App Store .NOSP + Wine64)"},
    {"acct_title", "Set up your account", "Configura il tuo account", "Configura tu cuenta", "Configurer votre compte", "Konto einrichten", "アカウントの設定"},
    {"acct_user", "Account Username (leave default or enter name):", "Nome utente account:", "Nombre de usuario:", "Nom d'utilisateur :", "Kontoname:", "ユーザー名:"},
    {"acct_pin", "Optional PIN (or click No thanks):", "PIN opzionale (oppure clicca No grazie):", "PIN opcional (o haz clic en No gracias):", "Code PIN optionnel :", "Optionale PIN:", "PIN (任意):"},
    {"no_thanks", "No thanks (Boot straight to desktop)", "No grazie (Avvia subito al desktop)", "No gracias (Ir directo al escritorio)", "Non merci (Bureau direct)", "Nein danke (Direkt zum Desktop)", "設定しない (デスクトップへ直行)"},
    {"disk_title", "Select target drive for installation", "Seleziona l'unità su cui installare", "Selecciona el disco de destino", "Sélectionnez le disque cible", "Ziellaufwerk auswählen", "インストール先ドライブの選択"},
    {"inst_msg", "Installing Nova OS 2.00 Beta 5 (Build 27400)...", "Installazione di Nova OS 2.00 Beta 5 (Build 27400)...", "Instalando Nova OS 2.00 Beta 5 (Build 27400)...", "Installation de Nova OS 2.00 Bêta 5...", "Nova OS 2.00 Beta 5 wird installiert...", "Nova OS 2.00 Beta 5 をインストール中..."},
    {"restart_now", "Restart Now", "Riavvia ora", "Reiniciar ahora", "Redémarrer", "Jetzt neu starten", "今すぐ再起動"},
    {"cont_desk", "Continue to Desktop", "Continua al desktop", "Continuar al escritorio", "Continuer vers le bureau", "Weiter zum Desktop", "デスクトップへ続行"},

    /* Desktop Shell & Start Menu */
    {"start_title", "Nova OS Start Menu", "Menu Start di Nova OS", "Menú Inicio de Nova OS", "Menu Démarrer Nova OS", "Nova OS Startmenü", "Nova OS スタートメニュー"},
    {"user_prefix", "User", "Utente", "Usuario", "Utilisateur", "Benutzer", "ユーザー"},
    {"apps_hdr", "Apps:", "App:", "Aplicaciones:", "Applications :", "Apps:", "アプリ:"},
    {"search_apps", "Search installed apps...", "Cerca app installate...", "Buscar aplicaciones instaladas...", "Rechercher des applications...", "Installierte Apps suchen...", "インストール済みアプリを検索..."},
    {"shut_down", "Shut Down", "Spegni", "Apagar", "Éteindre", "Herunterfahren", "シャットダウン"},
    {"restart", "Restart", "Riavvia", "Reiniciar", "Redémarrer", "Neu starten", "再起動"},
    {"act_toast_title", "Activate your PC", "Attiva il PC", "Activa tu PC", "Activez votre PC", "PC aktivieren", "PC のライセンス認証"},
    {"act_toast_body", "Your copy of Nova OS 2 is not activated.\nClick here to activate in Settings.", "La tua copia di Nova OS 2 non è attivata.\nClicca qui per attivarla nelle Impostazioni.", "Tu copia de Nova OS 2 no está activada.\nHaz clic aquí para activar en Configuración.", "Votre copie de Nova OS 2 n'est pas activée.\nCliquez ici pour activer dans Paramètres.", "Ihre Nova OS 2-Kopie ist nicht aktiviert.\nKlicken Sie hier zur Aktivierung.", "Nova OS 2 の認証が完了していません。\n設定から認証してください。"},
    {"net_conn", "Network Connections\nReal Wi-Fi (wpa_supplicant) & Ethernet (dhcpcd)", "Connessioni di rete\nWi-Fi reale (wpa_supplicant) ed Ethernet (dhcpcd)", "Conexiones de red\nWi-Fi real (wpa_supplicant) y Ethernet (dhcpcd)", "Connexions réseau\nWi-Fi et Ethernet", "Netzwerkverbindungen\nWLAN & Ethernet", "ネットワーク接続"},
    {"open_net", "Open WiFi / Ethernet Manager", "Apri Gestore Wi-Fi / Ethernet", "Abrir Gestor Wi-Fi / Ethernet", "Ouvrir Gestionnaire Wi-Fi", "WLAN / Ethernet-Manager öffnen", "Wi-Fi / Ethernet マネージャーを開く"},
    {"ethernet", "Ethernet", "Ethernet", "Ethernet", "Ethernet", "Ethernet", "イーサネット"},
    {"network", "Network", "Rete", "Red", "Réseau", "Netzwerk", "ネットワーク"},
    {"ctx_files", "Open File Explorer", "Apri Esplora file", "Abrir Explorador de archivos", "Ouvrir Explorateur de fichiers", "Datei-Explorer öffnen", "ファイルエクスプローラーを開く"},
    {"ctx_term", "Open Terminal", "Apri Terminale", "Abrir Terminal", "Ouvrir Terminal", "Terminal öffnen", "ターミナルを開く"},
    {"ctx_bg", "Personalize Background", "Personalizza sfondo", "Personalizar fondo", "Personnaliser l'arrière-plan", "Hintergrund anpassen", "背景をカスタマイズ"},
    {"ctx_disp", "Display Settings", "Impostazioni schermo", "Configuración de pantalla", "Paramètres d'affichage", "Anzeigeeinstellungen", "ディスプレイ設定"},

    /* Settings */
    {"settings", "Settings", "Impostazioni", "Configuración", "Paramètres", "Einstellungen", "設定"},
    {"tab_about", "About", "Informazioni", "Acerca de", "À propos", "Info", "バージョン情報"},
    {"tab_screen", "Screen", "Schermo", "Pantalla", "Écran", "Bildschirm", "画面"},
    {"tab_pers", "Personalization", "Personalizzazione", "Personalización", "Personnalisation", "Personalisierung", "個人用設定"},
    {"tab_act", "Activation", "Attivazione", "Activación", "Activation", "Aktivierung", "ライセンス認証"},
    {"tab_dt", "Date & Time", "Data e ora", "Fecha y hora", "Date et heure", "Datum & Uhrzeit", "日付と時刻"},
    {"tab_update", "Update", "Aggiornamento", "Actualización", "Mise à jour", "Updates", "更新"},
    {"about_hdr", "About Nova OS 2.00 Beta 5", "Informazioni su Nova OS 2.00 Beta 5", "Acerca de Nova OS 2.00 Beta 5", "À propos de Nova OS 2.00 Bêta 5", "Über Nova OS 2.00 Beta 5", "Nova OS 2.00 Beta 5 について"},
    {"scr_hdr", "Screen & Display", "Schermo e visualizzazione", "Pantalla y resolución", "Écran et affichage", "Bildschirm & Anzeige", "画面とディスプレイ"},
    {"scr_autofit", "Auto-Fit Biggest Screen", "Adatta allo schermo più grande", "Ajustar automáticamente la mayor pantalla", "Ajuster au plus grand écran", "Größten Bildschirm automatisch anpassen", "最大解像度に自動調整"},
    {"scr_apply", "Apply Resolution", "Applica risoluzione", "Aplicar resolución", "Appliquer la résolution", "Auflösung anwenden", "解像度を適用"},
    {"theme_lbl", "Theme:", "Tema:", "Tema:", "Thème :", "Design:", "テーマ:"},
    {"theme_light", "Light Mode", "Modalità chiara", "Modo claro", "Mode clair", "Heller Modus", "ライトモード"},
    {"theme_dark", "Dark Mode", "Modalità scura", "Modo oscuro", "Mode sombre", "Dunkler Modus", "ダークモード"},
    {"wp_light", "Default Light Wallpaper", "Sfondo chiaro predefinito", "Fondo claro predeterminado", "Fond clair par défaut", "Standard-Hell-Hintergrund", "標準ライト壁紙"},
    {"wp_dark", "Default Dark Wallpaper", "Sfondo scuro predefinito", "Fondo oscuro predeterminado", "Fond sombre par défaut", "Standard-Dunkel-Hintergrund", "標準ダーク壁紙"},
    {"wp_browse", "Browse Local Image File...", "Sfoglia file immagine locale...", "Examinar imagen local...", "Parcourir une image...", "Lokales Bild wählen...", "ローカル画像を選択..."},
    {"sys_font", "System Font:", "Carattere di sistema:", "Fuente del sistema:", "Police système :", "Systemschriftart:", "システムフォント:"},
    {"boot_spin", "Boot Spinner:", "Animazione avvio:", "Animación de arranque:", "Indicateur de démarrage :", "Start-Spinner:", "起動スピナー:"},
    {"spin_new", "New Spinner (newbootspin.fnt)", "Nuovo spinner (newbootspin.fnt)", "Nuevo spinner (newbootspin.fnt)", "Nouveau spinner (newbootspin.fnt)", "Neuer Spinner (newbootspin.fnt)", "新スピナー (newbootspin.fnt)"},
    {"spin_old", "Old Spinner (oldbootspin.fnt)", "Vecchio spinner (oldbootspin.fnt)", "Spinner clásico (oldbootspin.fnt)", "Ancien spinner (oldbootspin.fnt)", "Alter Spinner (oldbootspin.fnt)", "旧スピナー (oldbootspin.fnt)"},
    {"act_title", "Activation & Edition", "Attivazione ed Edizione", "Activación y Edición", "Activation et Édition", "Aktivierung & Edition", "ライセンス認証とエディション"},
    {"act_key_lbl", "Product key:", "Codice Product Key:", "Clave de producto:", "Clé de produit :", "Produktschlüssel:", "プロダクトキー:"},
    {"act_btn", "Activate", "Attiva", "Activar", "Activer", "Aktivieren", "認証"},
    {"act_change", "Change my product key", "Cambia il mio codice Product Key", "Cambiar mi clave de producto", "Changer ma clé de produit", "Produktschlüssel ändern", "プロダクトキーを変更"},
    {"act_change_prompt", "Change product key:", "Cambia codice Product Key:", "Cambiar clave de producto:", "Changer la clé de produit :", "Produktschlüssel ändern:", "プロダクトキーの変更:"},
    {"cancel", "Cancel", "Annulla", "Cancelar", "Annuler", "Abbrechen", "キャンセル"},
    {"dt_hdr", "Date, Time & Timezone", "Data, ora e fuso orario", "Fecha, hora y zona horaria", "Date, heure et fuseau horaire", "Datum, Uhrzeit & Zeitzone", "日付、時刻、タイムゾーン"},
    {"dt_24h", "Use 24-hour clock format", "Usa formato orario 24 ore", "Usar formato de 24 horas", "Format 24 heures", "24-Stunden-Format", "24時間表記を使用"},
    {"dt_sec", "Show seconds on taskbar clock", "Mostra i secondi nella barra delle applicazioni", "Mostrar segundos en la barra", "Afficher les secondes", "Sekunden anzeigen", "秒を表示"},
    {"dt_save", "Save Date & Time Settings", "Salva impostazioni data e ora", "Guardar fecha y hora", "Enregistrer date et heure", "Datum & Uhrzeit speichern", "日時設定を保存"},

    /* Update + Beta Testing + MR/SR */
    {"upd_hdr", "Nova OS Update Server", "Server aggiornamenti Nova OS", "Servidor de actualizaciones de Nova OS", "Serveur de mise à jour Nova OS", "Nova OS Update-Server", "Nova OS 更新サーバー"},
    {"upd_check", "Check for Updates", "Controlla aggiornamenti", "Buscar actualizaciones", "Rechercher des mises à jour", "Nach Updates suchen", "更新プログラムを確認"},
    {"upd_install", "Download & Install Update", "Scarica e installa aggiornamento", "Descargar e instalar actualización", "Télécharger et installer", "Herunterladen & Installieren", "ダウンロードしてインストール"},
    {"beta_title", "Beta Testing Program & Release Channels", "Programma Beta Testing e Canali di Rilascio", "Programa Beta y Canales de Lanzamiento", "Programme Bêta et Canaux", "Beta-Programm & Kanäle", "ベータテストとリリースチャネル"},
    {"beta_desc", "Channels:\n• MR (Main Release): Major builds & milestone releases.\n• SR (Side Release): Beta builds and small bug-fix updates alongside Main Releases.", "Canali disponibili:\n• MR (Main Release): Rilasci principali e versioni maggiori.\n• SR (Side Release): Build Beta e piccoli aggiornamenti correttivi oltre ai rilasci principali.", "Canales disponibles:\n• MR (Main Release): Versiones principales.\n• SR (Side Release): Compilaciones Beta y correcciones pequeñas junto con las versiones principales.", "Canaux :\n• MR (Main Release) : Versions majeures.\n• SR (Side Release) : Versions bêta et correctifs mineurs.", "Kanäle:\n• MR (Main Release): Hauptreleases.\n• SR (Side Release): Beta-Builds & kleine Fehlerbehebungen.", "チャネル:\n• MR (Main Release): メジャーリリース。\n• SR (Side Release): ベータ版および小規模なバグ修正リリース。"},
    {"beta_btn", "Apply for Beta Testing", "Richiedi partecipazione Beta Testing", "Solicitar pruebas Beta", "Postuler au programme Bêta", "Für Beta-Tests bewerben", "ベータテストに申し込む"},
    {"beta_applied_btn", "Applied for Beta Testing (SR Active)", "Iscritto a Beta Testing (Canale SR attivo)", "Inscrito en pruebas Beta (Canal SR activo)", "Inscrit au programme Bêta (SR actif)", "Für Beta-Tests beworben (SR aktiv)", "ベータテスト登録済み (SR有効)"},
    {"beta_applied_msg", "You've applied for beta testing — when new betas or small release bug fixes are released, you will receive them (SR & MR channels).", "Hai richiesto la partecipazione ai test Beta: quando verranno rilasciate nuove versioni Beta o piccoli aggiornamenti correttivi, li riceverai automaticamente (canali SR e MR).", "Has solicitado unirte a las pruebas Beta: cuando salgan nuevas betas o correcciones menores, las recibirás (canales SR y MR).", "Vous êtes inscrit aux tests bêta : vous recevrez les nouvelles versions bêta et correctifs mineurs (canaux SR et MR).", "Sie haben sich für Beta-Tests beworben – Sie erhalten künftig neue Betas und kleine Bugfixes (SR & MR).", "ベータテストに申し込みました。新しいベータ版や小規模修正リリースが公開されると受信できます (SR/MR)。"},
    {"beta_chan_mr", "Current Channel: MR (Main Release)", "Canale attuale: MR (Main Release)", "Canal actual: MR (Main Release)", "Canal actuel : MR (Main Release)", "Aktueller Kanal: MR (Main Release)", "現在のチャネル: MR (Main Release)"},
    {"beta_chan_sr", "Current Channel: SR (Side Release / Beta Applied)", "Canale attuale: SR (Side Release / Beta attivo)", "Canal actual: SR (Side Release / Beta activo)", "Canal actuel : SR (Side Release / Bêta)", "Aktueller Kanal: SR (Side Release / Beta)", "現在のチャネル: SR (Side Release / ベータ)"},
    {"act_is_act", "Activated!", "Attivato!", "¡Activado!", "Activé !", "Aktiviert!", "ライセンス認証済み!"},
    {"act_not_act", "Nova OS 2 is not activated.\nEnter a working Home or Pro Product Key below to activate:", "Nova OS 2 non è attivato.\nInserisci qui sotto un codice Product Key Home o Pro valido per attivare:", "Nova OS 2 no está activado.\nIntroduce una clave de producto Home o Pro válida abajo:", "Nova OS 2 n'est pas activé.\nEntrez une clé Home ou Pro valide ci-dessous :", "Nova OS 2 ist nicht aktiviert.\nGeben Sie einen gültigen Home/Pro-Schlüssel ein:", "Nova OS 2 はライセンス認証されていません。有効な Home/Pro キーを入力してください:"},
    {"act_bad_key", "Invalid product key. Check key format and try again.", "Codice Product Key non valido. Controlla il formato e riprova.", "Clave de producto no válida. Revisa el formato e inténtalo de nuevo.", "Clé de produit invalide. Vérifiez le format.", "Ungültiger Produktschlüssel.", "無効なプロダクトキーです。"},
    {"act_ok", "Activation succeeded!", "Attivazione completata!", "¡Activación completada!", "Activation réussie !", "Aktivierung erfolgreich!", "ライセンス認証が完了しました!"},
    {"ab_ver", "OS Version", "Versione OS", "Versión OS", "Version OS", "OS-Version", "OS バージョン"},
    {"ab_ed", "Edition", "Edizione", "Edición", "Édition", "Edition", "エディション"},
    {"ab_act_yes", "Activated", "Attivato", "Activado", "Activé", "Aktiviert", "認証済み"},
    {"ab_act_no", "Not Activated", "Non attivato", "No activado", "Non activé", "Nicht aktiviert", "未認証"},
    {"ab_acct", "Account", "Account", "Cuenta", "Compte", "Konto", "アカウント"},
    {"ab_lang", "Language", "Lingua", "Idioma", "Langue", "Sprache", "言語"},
    {"ab_kb", "Keyboard", "Tastiera", "Teclado", "Clavier", "Tastatur", "キーボード"},
    {"ab_mem", "Memory", "Memoria", "Memoria", "Mémoire", "Arbeitsspeicher", "メモリ"},
    {"ab_disp", "Display", "Schermo", "Pantalla", "Écran", "Anzeige", "ディスプレイ"},
    {"ab_spin", "Boot Spinner", "Animazione avvio", "Animación de inicio", "Spinner démarrage", "Start-Spinner", "起動画面"},
    {"ab_chan", "Channel", "Canale", "Canal", "Canal", "Kanal", "チャネル"},
    {"ab_last", "Last Update", "Ultimo aggiornamento", "Última actualización", "Dernière maj", "Letztes Update", "最終更新"},
    {"scr_info_fmt", "Graphics Adapter: %s\nActive Output: %s • Current Resolution: %s\nLargest Graphics Card Fit: %s (%d modes detected)", "Scheda grafica: %s\nUscita attiva: %s • Risoluzione attuale: %s\nRisoluzione massima scheda video: %s (%d modalità rilevate)", "Adaptador gráfico: %s\nSalida activa: %s • Resolución actual: %s\nMayor resolución soportada: %s (%d modos detectados)", "Carte graphique : %s\nSortie : %s • Résolution : %s\nPlus grande résolution : %s (%d modes)", "Grafikkarte: %s\nAusgang: %s • Auflösung: %s\nMaximale Auflösung: %s (%d Modi)", "GPU: %s\n出力: %s • 現在の解像度: %s\n最大推奨解像度: %s (%d モード)"},

    /* File Explorer */
    {"files", "File Explorer", "Esplora file", "Explorador de archivos", "Explorateur de fichiers", "Datei-Explorer", "ファイルエクスプローラー"},
    {"up", "↑ Up", "↑ Su", "↑ Subir", "↑ Haut", "↑ Hoch", "↑ 上へ"},
    {"new_folder", "New Folder", "Nuova cartella", "Nueva carpeta", "Nouveau dossier", "Neuer Ordner", "新しいフォルダ"},
    {"dl_url", "↓ Download URL", "↓ Scarica URL", "↓ Descargar URL", "↓ Télécharger URL", "↓ URL laden", "↓ URLからダウンロード"},
    {"delete", "Delete", "Elimina", "Eliminar", "Supprimer", "Löschen", "削除"},
    {"this_pc", "This PC", "Questo PC", "Este equipo", "Ce PC", "Dieser PC", "PC"},
    {"local_disk", "Local Disk (C:)", "Disco locale (C:)", "Disco local (C:)", "Disque local (C:)", "Lokaler Datenträger (C:)", "ローカルディスク (C:)"},
    {"desktop", "Desktop", "Scrivania", "Escritorio", "Bureau", "Desktop", "デスクトップ"},
    {"downloads", "Downloads", "Download", "Descargas", "Téléchargements", "Downloads", "ダウンロード"},
    {"documents", "Documents", "Documenti", "Documentos", "Documents", "Dokumente", "ドキュメント"},
    {"pictures", "Pictures", "Immagini", "Imágenes", "Images", "Bilder", "ピクチャ"},
    {"videos", "Videos", "Video", "Vídeos", "Vidéos", "Videos", "ビデオ"},
    {"music", "Music", "Musica", "Música", "Musique", "Musik", "ミュージック"},
    {"packages", "Packages (.NOSP)", "Pacchetti (.NOSP)", "Paquetes (.NOSP)", "Paquets (.NOSP)", "Pakete (.NOSP)", "パッケージ (.NOSP)"},
    {"drives_hdr", "Devices and drives:", "Dispositivi e unità:", "Dispositivos y unidades:", "Périphériques et lecteurs :", "Geräte und Laufwerke:", "デバイスとドライブ:"},
    {"empty_dir", "This folder is empty.", "Questa cartella è vuota.", "Esta carpeta está vacía.", "Ce dossier est vide.", "Dieser Ordner ist leer.", "このフォルダは空です。"},
    {"drives_ready", "drive(s) ready", "unità pronte", "unidad(es) lista(s)", "lecteur(s) prêt(s)", "Laufwerk(e) bereit", "台のドライブが利用可能"},

    /* Browser */
    {"new_tab", "+ Tab", "+ Scheda", "+ Pestaña", "+ Onglet", "+ Tab", "+ タブ"},
    {"close_tab", "× Tab", "× Chiudi", "× Cerrar", "× Fermer", "× Schließen", "× 閉じる"},
    {"ready", "Ready", "Pronto", "Listo", "Prêt", "Bereit", "準備完了"},
    {"loading", "Loading...", "Caricamento...", "Cargando...", "Chargement...", "Wird geladen...", "読み込み中..."},

    /* App Store (.NOSP Live Repository) */
    {"store_title", "Nova App Store", "Nova App Store", "Tienda Nova", "Nova App Store", "Nova App Store", "Nova App Store"},
    {"store_sub", "Download & install native .NOSP applications from live Nova OS servers", "Scarica e installa applicazioni native .NOSP dai server Nova OS", "Descarga e instala aplicaciones nativas .NOSP desde los servidores de Nova OS", "Téléchargez et installez des applications natives .NOSP", "Native .NOSP-Anwendungen vom Nova-OS-Server laden", "Nova OS サーバーからネイティブ .NOSP アプリをダウンロード"},
    {"store_connecting", "Connecting to Nova OS .NOSP repository...", "Connessione al server .NOSP di Nova OS...", "Conectando al servidor .NOSP de Nova OS...", "Connexion au dépôt .NOSP...", "Verbindung zum .NOSP-Server...", ".NOSP リポジトリに接続中..."},
    {"store_offline", "Server offline — connect to Wi-Fi/Ethernet and press Refresh to download .NOSP apps.", "Server non raggiungibile — verifica la connessione e premi Aggiorna per scaricare le app .NOSP.", "Servidor sin conexión — conéctate a Internet y pulsa Actualizar para descargar apps .NOSP.", "Serveur hors ligne — vérifiez la connexion puis Actualiser.", "Server offline — Verbindung prüfen und Aktualisieren.", "オフライン — ネットワークを確認して更新を押してください。"},
    {"store_search", "Search .NOSP packages (e.g. Chrome, Calculator, Terminal)...", "Cerca pacchetti .NOSP (es. Chrome, Calcolatrice, Terminale)...", "Buscar paquetes .NOSP (ej. Chrome, Calculadora, Terminal)...", "Rechercher des paquets .NOSP...", ".NOSP-Pakete suchen...", ".NOSP パッケージを検索..."},
    {"store_refresh", "Refresh", "Aggiorna", "Actualizar", "Actualiser", "Aktualisieren", "更新"},
    {"store_install", "Install", "Installa", "Instalar", "Installer", "Installieren", "インストール"},
    {"store_uninstall", "Uninstall", "Disinstalla", "Desinstalar", "Désinstaller", "Deinstallieren", "アンインストール"},
    {"store_open", "Open", "Apri", "Abrir", "Ouvrir", "Öffnen", "開く"},
};

const char *novaos_i18n_tr(const char *lang, const char *key) {
    if (!key) return "";
    int col = 0; /* en */
    if (lang) {
        if (strncmp(lang, "it", 2) == 0) col = 1;
        else if (strncmp(lang, "es", 2) == 0) col = 2;
        else if (strncmp(lang, "fr", 2) == 0) col = 3;
        else if (strncmp(lang, "de", 2) == 0) col = 4;
        else if (strncmp(lang, "ja", 2) == 0) col = 5;
    }
    size_t n = sizeof(g_tr) / sizeof(g_tr[0]);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(g_tr[i].key, key) == 0) {
            const char *v = g_tr[i].en;
            if (col == 1 && g_tr[i].it) v = g_tr[i].it;
            else if (col == 2 && g_tr[i].es) v = g_tr[i].es;
            else if (col == 3 && g_tr[i].fr) v = g_tr[i].fr;
            else if (col == 4 && g_tr[i].de) v = g_tr[i].de;
            else if (col == 5 && g_tr[i].ja) v = g_tr[i].ja;
            return v ? v : g_tr[i].en;
        }
    }
    return key;
}

typedef struct {
    const char *id;
    const char *it;
    const char *es;
    const char *fr;
    const char *de;
    const char *ja;
} AppTrRow;

static const AppTrRow g_app_tr[] = {
    {"files",       "Esplora file",       "Explorador",        "Fichiers",        "Dateien",       "ファイル"},
    {"wifi",        "Wi-Fi/Ethernet",     "Wi-Fi/Ethernet",    "Wi-Fi/Ethernet",  "WLAN/Ethernet", "Wi-Fi/有線"},
    {"settings",    "Impostazioni",       "Configuración",     "Paramètres",      "Einstellungen", "設定"},
    {"appstore",    "App Store",          "Tienda de Apps",    "App Store",       "App Store",     "アプリストア"},
    {"clock",       "Orologio",           "Reloj",             "Horloge",         "Uhr",           "時計"},
    {"calendar",    "Calendario",         "Calendario",        "Calendrier",      "Kalender",      "カレンダー"},
    {"calculator",  "Calcolatrice",       "Calculadora",       "Calculatrice",    "Rechner",       "電卓"},
    {"notepad",     "Blocco note",        "Bloc de notas",     "Bloc-notes",      "Editor",        "メモ帳"},
    {"tasks",       "Attività",           "Tareas",            "Tâches",          "Aufgaben",      "タスク"},
    {"codeide",     "Code Studio",        "Code Studio",       "Code Studio",     "Code Studio",   "Code Studio"},
    {"chrome",      "Chrome",             "Chrome",            "Chrome",          "Chrome",        "Chrome"},
    {"youtube",     "YouTube",            "YouTube",           "YouTube",         "YouTube",       "YouTube"},
    {"exetonosp",   "EXE in NOSP",        "EXE a NOSP",        "EXE vers NOSP",   "EXE zu NOSP",   "EXE to NOSP"},
    {"terminal",    "Terminale",          "Terminal",          "Terminal",        "Terminal",      "ターミナル"},
    {"videoplayer", "Lettore Video",      "Reproductor Video", "Lecteur Vidéo",   "Videoplayer",   "ビデオ"},
    {"dvdplayer",   "Lettore DVD",        "Reproductor DVD",   "Lecteur DVD",     "DVD-Player",    "DVD"},
    {"musicstudio", "Lettore Musica",     "Música",            "Musique",         "Musikplayer",   "音楽"},
    {"paintstudio", "Paint Studio",       "Paint Studio",      "Paint Studio",    "Paint Studio",  "ペイント"},
    {"imageviewer", "Foto",               "Fotos",             "Photos",          "Fotos",         "フォト"},
    {"sysmonitor",  "Gestore attività",   "Monitor Sistema",   "Gestionnaire",    "Task-Manager",  "タスク管理"},
    {"diskutil",    "Gestore dischi",     "Gestor de Discos",  "Disques",         "Laufwerke",     "ディスク"},
    {"nettools",    "Strumenti Rete",     "Herram. de Red",    "Outils Réseau",   "Netzwerktools", "ネットツール"},
    {"weather",     "Meteo",              "Clima",             "Météo",           "Wetter",        "天気"},
    {"journal",     "Diario",             "Diario",            "Journal",         "Tagebuch",      "日記"},
    {"recorder",    "Registratore",       "Grabadora",         "Enregistreur",    "Rekorder",      "録音"},
    {"budget",      "Bilancio casa",      "Presupuesto",       "Budget",          "Budget",        "家計簿"},
    {"sticky",      "Note rapide",        "Notas adhesivas",   "Pense-bête",      "Notizen",       "付箋"},
    {"memory",      "Memory Match",       "Memoria",           "Mémoire",         "Memory",        "神経衰弱"},
    {"devtools",    "Strumenti Dev",      "DevTools",          "DevTools",        "DevTools",      "開発ツール"},
};

const char *novaos_i18n_app_label(const char *lang, const char *app_id, const char *fallback) {
    if (!lang || !app_id || strncmp(lang, "en", 2) == 0) return fallback ? fallback : app_id;
    size_t n = sizeof(g_app_tr) / sizeof(g_app_tr[0]);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(g_app_tr[i].id, app_id) == 0) {
            if (strncmp(lang, "it", 2) == 0) return g_app_tr[i].it;
            if (strncmp(lang, "es", 2) == 0) return g_app_tr[i].es;
            if (strncmp(lang, "fr", 2) == 0) return g_app_tr[i].fr;
            if (strncmp(lang, "de", 2) == 0) return g_app_tr[i].de;
            if (strncmp(lang, "ja", 2) == 0) return g_app_tr[i].ja;
        }
    }
    return fallback ? fallback : app_id;
}
