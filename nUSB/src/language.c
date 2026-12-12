#include "language.h"
#include "common/language.h"

#include <stdio.h>
#include <string.h>

const char *const language_help[LANGUAGE_HELP_COUNT][3] = {
    {"Home\tUSB / Internal files", "主页\tUSB 文件／内部文件", "Accueil\tFichiers USB / internes"},
    {"Esc at home\tExit nUSB", "主页按 Esc\t退出 nUSB", "Échap à l'accueil\tQuitter nUSB"},
    {"Up/Down\tSelect", "上下\t选择", "Haut/Bas\tChoisir"},
    {"Shift+Up/Down\tDirectory page", "Shift+上下\t目录翻页", "Maj+Haut/Bas\tPage du dossier"},
    {"Enter\tFolder / Open with", "Enter\t打开目录／选择打开方式", "Entrée\tDossier / Ouvrir avec"},
    {"Space\tSelect / deselect", "空格\t选中／取消选中", "Espace\tSélectionner / retirer"},
    {"Menu\tSelect all / invert", "Menu\t全选／反选", "Menu\tTout choisir / inverser"},
    {"Search\tCurrent folder", "搜索\t在当前目录查找", "Chercher\tDossier actuel"},
    {"Esc in search\tClear filter", "搜索后按 Esc\t清除筛选", "Échap après recherche\tEffacer le filtre"},
    {"Sort\tName / size / date", "排序\t名称／大小／修改时间", "Tri\tNom / taille / date"},
    {"Right\tDetails, including folders", "右\t详情（包括文件夹）", "Droite\tDétails, dossiers inclus"},
    {"Esc\tParent folder", "Esc\t上级目录", "Échap\tDossier parent"},
    {"Esc at root\tHome", "根目录按 Esc\t返回主页", "Échap à la racine\tAccueil"},
    {"Menu\tCopy / Move", "Menu\t复制／移动", "Menu\tCopier / Déplacer"},
    {"Menu\tRename / Delete", "Menu\t重命名／删除", "Menu\tRenommer / Supprimer"},
    {"Trash\tEnter restores, Del erases", "回收站\tEnter 还原，Del 永久删除", "Corbeille\tEntrée : restaurer, Del : effacer"},
    {"Undo delete\tRestore last item", "撤销删除\t恢复最近删除的一项", "Annuler\tRestaurer le dernier élément"},
    {"Space during copy\tPause / resume", "复制时按空格\t暂停／继续", "Espace en copie\tPause / reprise"},
    {"Interrupted copy\tRetry, then Resume", "中断后续传\t重试原复制，选择续传", "Copie interrompue\tRéessayer puis reprendre"},
    {"Menu: Storage\tSwitch storage", "Menu：存储\t切换存储", "Menu : Stockage\tChanger de stockage"},
    {"Menu: Refresh\tReload directory", "Menu：刷新\t重新加载目录", "Menu : Actualiser\tRecharger le dossier"},
    {"Language\tEnglish / Chinese / French", "语言\t英语／中文／法语", "Langue\tAnglais / chinois / français"},
    {"Destination\tChoose a folder", "目标选择\t选择文件夹", "Destination\tChoisir un dossier"},
    {"U\tUse this folder", "U\t使用当前文件夹", "U\tChoisir ce dossier"},
    {"S\tSwitch storage", "S\t切换存储", "S\tChanger de stockage"},
    {"Menu\tNew folder / Cancel", "Menu\t新建文件夹／取消", "Menu\tNouveau dossier / Annuler"},
    {"Conflicts\tSkip keeps target", "冲突\t跳过时保留目标", "Conflit\tIgnorer : garder la cible"},
    {"Skip\tDefault conflict choice", "跳过\t默认冲突选项", "Ignorer\tChoix de conflit par défaut"},
    {"Conflicts\tNew name / Cancel job", "冲突\t其他名称／取消操作", "Conflit\tAutre nom / Annuler la tâche"},
    {"Esc during job\tCancel after current I/O", "操作中按 Esc\t当前读写结束后取消", "Échap pendant tâche\tAnnuler après l'E/S en cours"},
    {"Cancel / Failure\tCompleted files stay", "取消／失败\t已完成的文件保留", "Annulation / Échec\tFichiers terminés conservés"},
    {"Cross-storage move\tCopy all, then delete", "跨存储移动\t先全部复制，再删除", "Déplacement croisé\tTout copier, puis effacer"},
    {"Name editing\tCursor and characters", "编辑名称\t光标与字符", "Édition du nom\tCurseur et caractères"},
    {"Left/Right/Home\tMove cursor", "左／右／Home\t移动光标", "Gauche/Droite/Home\tDéplacer le curseur"},
    {"Ctrl+Right\tEnd of name", "Ctrl+右\t名称末尾", "Ctrl+Droite\tFin du nom"},
    {"Del\tDelete next", "Del\t删除后方", "Del\tSupprimer après"},
    {"Ctrl+Del\tBackspace", "Ctrl+Del\t删除前方", "Ctrl+Del\tSupprimer avant"},
    {"Catalog\tUnicode character input", "Catalog\t输入 Unicode 字符", "Catalog\tSaisie de caractère Unicode"},
    {"Flag\tPinyin: nedit-pinyin.tns", "Flag\t拼音：nedit-pinyin.tns", "Flag\tPinyin : nedit-pinyin.tns"},
    {"U+ code\t1-6 hex digits", "U+ 编码\t1–6 位十六进制数", "Code U+\t1–6 chiffres hexadécimaux"},
    {"Enter\tInsert Unicode character", "Enter\t插入 Unicode 字符", "Entrée\tInsérer le caractère Unicode"},
    {"Filesystems\tFAT32 / exFAT", "文件系统\tFAT32／exFAT", "Systèmes de fichiers\tFAT32 / exFAT"},
    {"Dirty exFAT\tRead-only", "脏 exFAT 卷\t只读", "exFAT sale\tLecture seule"},
    {"Files >2 GiB\tUse nUSB, not OS browser", "文件 >2 GiB\t用 nUSB，勿用系统浏览", "Fichiers >2 Gio\tUtiliser nUSB, pas le système"},
    {"OS long names\tTemporary identity tokens", "系统长文件名\t使用临时身份标记", "Noms longs système\tIdentifiants temporaires"},
    {"Deep paths\tUSB/~nUSB-paths", "深层路径\tUSB/~nUSB-paths", "Chemins profonds\tUSB/~nUSB-paths"},
    {"Details\tOriginal and system paths", "详情\t原始与系统入口路径", "Détails\tChemins d'origine et système"},
    {"Portal scans\tMay be slow on large drives", "入口扫描\t大容量设备可能较慢", "Analyse des accès\tGrands disques : parfois lente"},
    {"Auto-start\tPut nusb.tns in ndless/startup", "开机驻留\tnusb.tns 放入 ndless/startup", "Démarrage\tnusb.tns dans ndless/startup"},
    {"Resident USB update\tRestart afterwards", "更新驻留 USB\t更新后请重启", "Mise à jour USB\tRedémarrer après mise à jour"},
    {"USB connection\tOTG + adequate power", "USB 连接\tOTG 连接，供电充足", "Connexion USB\tOTG + alimentation suffisante"},
    {"Resident\tCX II, OS 6.4.0.74", "驻留程序\tCX II，OS 6.4.0.74", "Programme résident\tCX II, OS 6.4.0.74"},
    {"Ndless\tStandard r2022+ required", "Ndless\t需要标准 r2022+", "Ndless\tStandard r2022+ requis"}
};

static Language current;
static char settings_path[260];
static const char *const codes[] = {"en", "zh", "fr"};
static const char *const names[] = {"English", "中文", "Français"};

/* Sorted by the English key for binary search. */
static const struct {
    const char *english;
    const char *chinese;
    const char *french;
} messages[] = {
    {"%llu / %llu bytes (%u%%)", "%llu / %llu 字节 (%u%%)", "%llu / %llu octets (%u%%)"},
    {"%s/s   %llu s remaining", "%s/s   剩余 %llu 秒", "%s/s   reste %llu s"},
    {"1-6 hex digits; Enter inserts; Esc returns", "1–6位十六进制；Enter插入；Esc返回", "1–6 chiffres hex. ; Enter insère ; Esc retour"},
    {"<DIR>", "<目录>", "<DOS>"},
    {"About", "关于", "À propos"},
    {"At most 6 hexadecimal digits", "最多6位十六进制数字", "6 chiffres hexadécimaux maximum"},
    {"Available", "可用空间", "Disponible"},
    {"Back up and repair", "备份并修复", "Sauvegarder et réparer"},
    {"Backup:", "备份：", "Sauvegarde :"},
    {"CX II required", "需要 CX II", "CX II requis"},
    {"Cancel", "取消", "Annuler"},
    {"Cancel destination selection", "取消目标选择", "Annuler le choix du dossier"},
    {"Cancel operation", "取消操作", "Annuler l’opération"},
    {"Cancel requested; finishing current I/O", "已请求取消，正在完成当前读写", "Annulation demandée ; fin de l’E/S en cours"},
    {"Cancelled - Ctrl+R to refresh", "已取消；Ctrl+R刷新", "Annulé ; Ctrl+R pour actualiser"},
    {"Cancelled; completed items kept", "已取消；已完成的项目保留", "Annulé ; éléments terminés conservés"},
    {"Cancelling", "正在取消", "Annulation"},
    {"Cannot create USB folder", "无法创建 USB 文件夹", "Impossible de créer le dossier USB"},
    {"Cannot edit name (memory or encoding)", "无法编辑名称（内存或编码问题）", "Nom non modifiable (mémoire ou encodage)"},
    {"Cannot inspect USB folder", "无法检查 USB 文件夹", "Impossible d’inspecter le dossier USB"},
    {"Cannot open file", "无法打开文件", "Ouverture impossible"},
    {"Catalog: U+  Enter: Accept  Esc: Cancel", "Catalog: U+  Enter: 确定  Esc: 取消", "Catalog: U+  Enter: OK  Esc: Annuler"},
    {"Character not allowed in a filename", "文件名不能包含此字符", "Caractère interdit dans un nom de fichier"},
    {"Check USB space accounting", "检查 U 盘空间统计", "Vérifier l’espace USB"},
    {"Check this volume on a computer before writing.", "写入前请在电脑上检查此卷。", "Vérifiez ce volume sur un ordinateur avant d’écrire."},
    {"Choose another name", "选择其他名称", "Choisir un autre nom"},
    {"Close USB documents and retry", "请关闭 USB 文档后重试", "Fermez les documents USB et réessayez"},
    {"Completed", "已完成", "Terminé"},
    {"Conflict", "目标冲突", "Conflit"},
    {"Connect an OTG drive", "请连接 OTG 存储设备", "Branchez un disque OTG"},
    {"Connect an OTG drive; Menu: Storage", "请连接 OTG 设备；Menu：存储", "Branchez un disque OTG ; Menu : Stockage"},
    {"Connect or reinsert an OTG drive", "请连接或重新插入 OTG 设备", "Branchez ou rebranchez un disque OTG"},
    {"Copy", "复制", "Copier"},
    {"Copying", "正在复制", "Copie"},
    {"Could not load nedit-pinyin.tns", "无法加载 nedit-pinyin.tns", "Impossible de charger nedit-pinyin.tns"},
    {"Delete", "删除", "Supprimer"},
    {"Delete permanently", "永久删除", "Supprimer définitivement"},
    {"Deleting", "正在删除", "Suppression"},
    {"Destination already exists", "目标已存在", "La destination existe déjà"},
    {"Destination:", "目标：", "Destination :"},
    {"Directory", "目录", "Dossier"},
    {"Directory or file not found", "找不到目录或文件", "Dossier ou fichier introuvable"},
    {"Disk order", "原始顺序", "Ordre du disque"},
    {"Documents", "文档", "Documents"},
    {"Documents folder unavailable", "文档文件夹不可用", "Dossier Documents indisponible"},
    {"Dot names are not allowed", "名称不能为 . 或 ..", "Les noms . et .. sont interdits"},
    {"Drive disconnected - refresh to reconnect", "设备已断开，请刷新以重新连接", "Disque débranché ; actualisez pour reconnecter"},
    {"Eject USB", "安全弹出 U 盘", "Éjecter le disque USB"},
    {"Empty directory", "空目录", "Dossier vide"},
    {"Enter 1-6 hexadecimal digits", "请输入1–6位十六进制数字", "Saisissez 1–6 chiffres hexadécimaux"},
    {"Enter: Apply   Esc: Back", "Enter: 应用  Esc: 返回", "Enter: Appliquer  Esc: Retour"},
    {"Enter: Choose   Esc: Cancel", "Enter: 选择  Esc: 取消", "Enter: Choisir  Esc: Annuler"},
    {"Enter: Choose   Esc: Cancel operation", "Enter: 选择  Esc: 取消操作", "Enter: Choisir  Esc: Annuler"},
    {"Enter: Restore   Del: Delete   Esc: Back", "Enter: 还原   Del: 删除   Esc: 返回", "Entrée : restaurer   Del : effacer   Échap"},
    {"Esc: Back", "Esc: 返回", "Échap : retour"},
    {"Esc: Exit", "Esc: 退出", "Esc: Quitter"},
    {"Esc: Request cancellation", "Esc: 请求取消", "Esc: Demander l’annulation"},
    {"Exit", "退出", "Quitter"},
    {"FAT32 / exFAT file manager and OS folder", "FAT32 / exFAT 文件管理及系统文件夹", "Gestionnaire FAT32 / exFAT et dossier système"},
    {"File exceeds destination size limit", "文件超过目标大小上限", "Le fichier dépasse la limite de destination"},
    {"File size (bytes):", "文件大小（字节）：", "Taille du fichier (octets) :"},
    {"Filesystem I/O error", "文件系统读写错误", "Erreur d’E/S du système de fichiers"},
    {"Finishing", "正在收尾", "Finalisation"},
    {"First failure:", "首个失败路径：", "Premier échec :"},
    {"Flag: Pinyin   Ctrl+Del: Backspace", "Flag: 拼音   Ctrl+Del: 退格", "Flag : pinyin   Ctrl+Del : retour arrière"},
    {"Help", "帮助", "Aide"},
    {"Hex preview", "十六进制预览", "Aperçu hexadécimal"},
    {"Install the app beside nUSB or in Documents", "请将程序放在 nUSB 同目录或文档根目录", "Installer près de nUSB ou dans Documents"},
    {"Internal", "内部", "Interne"},
    {"Invalid FAT32 geometry", "FAT32 卷布局无效", "Géométrie FAT32 invalide"},
    {"Invalid UTF-8 or name too long", "UTF-8 无效或名称过长", "UTF-8 invalide ou nom trop long"},
    {"Invalid Unicode scalar", "Unicode 码点无效", "Valeur scalaire Unicode invalide"},
    {"Invalid exFAT boot checksum", "exFAT 引导区校验和无效", "Somme de contrôle du démarrage exFAT invalide"},
    {"Invalid exFAT geometry", "exFAT 卷布局无效", "Géométrie exFAT invalide"},
    {"Invalid name or destination", "名称或目标无效", "Nom ou destination invalide"},
    {"Invert selection", "反选", "Inverser la sélection"},
    {"Language", "语言", "Langue"},
    {"Language changed; setting not saved", "语言已更改；设置未保存", "Langue modifiée ; réglage non enregistré"},
    {"Language saved", "语言已保存", "Langue enregistrée"},
    {"Largest first", "大小：从大到小", "Taille décroissante"},
    {"Move", "移动", "Déplacer"},
    {"Move to trash", "移入回收站", "Mettre à la corbeille"},
    {"Name A-Z", "名称：升序", "Nom A-Z"},
    {"Name Z-A", "名称：降序", "Nom Z-A"},
    {"Name cannot end in a dot or space", "名称不能以点或空格结尾", "Le nom ne peut finir par un point ou une espace"},
    {"Name exceeds 255 UTF-16 units or 765 bytes", "名称超过255个UTF-16单元或765字节", "Nom de plus de 255 unités UTF-16 ou 765 octets"},
    {"Name is empty", "名称为空", "Le nom est vide"},
    {"Native filesystem ABI unsupported", "不支持此原生文件系统 ABI", "ABI du système de fichiers natif non prise en charge"},
    {"Native filesystem clock ABI unsupported", "不支持此原生文件系统时钟 ABI", "ABI de l’horloge du système de fichiers natif non prise en charge"},
    {"Native filesystem hook conflict", "原生文件系统挂钩冲突", "Conflit d’interception du système de fichiers natif"},
    {"Native rename ABI unsupported", "不支持此原生重命名 ABI", "ABI du renommage natif non prise en charge"},
    {"Native rename hook conflict", "原生重命名挂钩冲突", "Conflit d’interception du renommage natif"},
    {"New folder", "新建文件夹", "Nouveau dossier"},
    {"Newest first", "修改时间：从新到旧", "Plus récents d’abord"},
    {"No matches", "未找到匹配项", "Aucun résultat"},
    {"OS 6.4 required", "需要 OS 6.4", "OS 6.4 requis"},
    {"Oldest first", "修改时间：从旧到新", "Plus anciens d’abord"},
    {"Open with", "打开方式", "Ouvrir avec"},
    {"Operation denied", "操作被拒绝", "Opération refusée"},
    {"Original name:", "原始名称：", "Nom d’origine :"},
    {"Original path:", "原始路径：", "Chemin d’origine :"},
    {"Out of memory", "内存不足", "Mémoire insuffisante"},
    {"Overwrite", "覆盖目标文件", "Remplacer le fichier"},
    {"Path too long", "路径过长", "Chemin trop long"},
    {"Paused", "已暂停", "En pause"},
    {"Read-only exFAT: check volume on a computer", "exFAT只读：请在电脑上检查此卷", "exFAT en lecture seule : vérifiez le volume sur un ordinateur"},
    {"Read-only storage or file", "存储或文件为只读", "Stockage ou fichier en lecture seule"},
    {"Reading directory...", "正在读取目录…", "Lecture du dossier…"},
    {"Refresh", "刷新", "Actualiser"},
    {"Removing source", "正在删除源", "Suppression de la source"},
    {"Rename", "重命名", "Renommer"},
    {"Restart to restore USB folder", "请重启以恢复 USB 文件夹", "Redémarrez pour rétablir le dossier USB"},
    {"Restart to update nUSB", "请重启以更新 nUSB", "Redémarrez pour mettre à jour nUSB"},
    {"Restore backup", "还原备份", "Restaurer la sauvegarde"},
    {"Result", "结果", "Résultat"},
    {"Resume", "续传", "Reprendre"},
    {"Safe to remove USB drive", "现在可以拔出 U 盘", "Retrait du disque possible"},
    {"Scanned: %llu   Copied: %llu", "已扫描：%llu  已复制：%llu", "Analysés : %llu   Copiés : %llu"},
    {"Scanning", "正在扫描", "Analyse"},
    {"Search", "搜索", "Rechercher"},
    {"Select USB storage first", "请先切换到 U 盘", "Sélectionnez le disque USB"},
    {"Select a file or directory first", "请先选择文件或目录", "Sélectionnez d’abord un fichier ou un dossier"},
    {"Select all", "全选", "Tout sélectionner"},
    {"Skip (keep existing target)", "跳过（保留现有目标）", "Ignorer (garder la cible existante)"},
    {"Skipped: %llu   Deleted: %llu", "已跳过：%llu  已删除：%llu", "Ignorés : %llu   Supprimés : %llu"},
    {"Smallest first", "大小：从小到大", "Taille croissante"},
    {"Sort", "排序", "Trier"},
    {"Source:", "源：", "Source :"},
    {"Space accounting checked", "空间统计检查通过", "Espace vérifié"},
    {"Space count mismatch. Save the original sector in Documents before updating it.", "空间统计与分配表不符。修复前将原扇区备份到文档根目录。", "Espace incohérent. Sauvegarder le secteur dans Documents avant correction."},
    {"Space: Pause / Resume   Esc: Cancel", "空格: 暂停／继续   Esc: 取消", "Espace : pause / reprise   Échap : annuler"},
    {"Space: Select   Enter: Open   Menu", "空格: 选择   Enter: 打开   Menu", "Espace : choisir   Entrée : ouvrir   Menu"},
    {"Storage", "存储", "Stockage"},
    {"Storage full", "存储已满", "Stockage plein"},
    {"Storage space", "存储空间", "Espace disque"},
    {"System entry path (after exiting nUSB):", "系统入口路径（退出nUSB后）：", "Chemin d’accès système (après avoir quitté nUSB) :"},
    {"Tokens expire on media change or foreground access.", "更换介质或前台访问后，身份标记失效。", "Les identifiants expirent après un changement de support ou un accès au premier plan."},
    {"Total", "总容量", "Total"},
    {"Trash", "回收站", "Corbeille"},
    {"Trash is empty", "回收站为空", "Corbeille vide"},
    {"U: Use this folder   S: Switch storage   Menu", "U: 使用此目录  S: 切换存储  Menu", "U: Ce dossier  S: Stockage  Menu"},
    {"USB API unavailable", "USB 接口不可用", "API USB indisponible"},
    {"USB I/O error", "USB 读写错误", "Erreur d’E/S USB"},
    {"USB browser refresh unsupported", "不支持刷新系统文档列表", "Actualisation des documents non prise en charge"},
    {"USB busy", "USB 忙", "USB occupé"},
    {"USB cancelled", "USB 操作已取消", "Opération USB annulée"},
    {"USB command failed", "USB 命令失败", "Échec de la commande USB"},
    {"USB device unsupported", "不支持此 USB 设备", "Périphérique USB non pris en charge"},
    {"USB disconnected; reconnect drive", "USB 已断开，请重新连接", "USB débranché ; reconnectez le disque"},
    {"USB drive is write-protected", "USB 设备已写保护", "Disque USB protégé en écriture"},
    {"USB endpoint stalled", "USB 端点停滞", "Point de terminaison USB bloqué"},
    {"USB entry unsupported", "不支持此 USB 入口", "Point d’entrée USB non pris en charge"},
    {"USB event hook conflict", "USB 事件挂钩冲突", "Conflit d’événements USB"},
    {"USB filesystem lock unavailable", "USB 文件系统锁不可用", "Verrou du système de fichiers USB indisponible"},
    {"USB folder must be empty", "USB 文件夹必须为空", "Le dossier USB doit être vide"},
    {"USB hook conflict", "USB 挂钩冲突", "Conflit d’interception USB"},
    {"USB name is already in use", "USB 名称已被占用", "Le nom USB est déjà utilisé"},
    {"USB protocol error", "USB 协议错误", "Erreur de protocole USB"},
    {"USB timeout", "USB 超时", "Délai USB dépassé"},
    {"Undo delete", "撤销删除", "Annuler la suppression"},
    {"Unpublished temporary file:", "尚未发布的临时文件：", "Fichier temporaire non publié :"},
    {"Unsupported USB device", "不支持此 USB 设备", "Périphérique USB non pris en charge"},
    {"Unsupported exFAT bitmap layout", "不支持此 exFAT 位图布局", "Disposition du bitmap exFAT non prise en charge"},
    {"Unsupported filesystem", "不支持此文件系统", "Système de fichiers non pris en charge"},
    {"Up/Down: Page   Ctrl+Right: End   Esc", "上下: 翻页   Ctrl+右: 末页   Esc: 返回", "Haut/Bas : page   Ctrl+Droite : fin   Échap"},
    {"Up/Down: Scroll   Enter: Acknowledge", "上/下: 滚动  Enter: 确认", "Haut/Bas: Défiler  Enter: OK"},
    {"Up/Down: Scroll   Esc / Enter: Back", "上/下: 滚动  Esc / Enter: 返回", "Haut/Bas: Défiler  Esc / Enter: Retour"},
    {"Use nUSB for files larger than 2 GiB", "大于2 GiB的文件请用nUSB", "Utilisez nUSB pour les fichiers de plus de 2 Gio"},
    {"nUSB - Choose name", "nUSB - 选择名称", "nUSB - Choisir un nom"},
    {"nUSB - Destination exists", "nUSB - 目标已存在", "nUSB - La destination existe"},
    {"nUSB - Destination folder", "nUSB - 目标文件夹", "nUSB - Dossier de destination"},
    {"nUSB - Details", "nUSB - 详情", "nUSB - Détails"},
    {"nUSB - File operation", "nUSB - 文件操作", "nUSB - Opération sur les fichiers"},
    {"nUSB - Language", "nUSB - 语言", "nUSB - Langue"},
    {"nUSB - Menu", "nUSB - 菜单", "nUSB - Menu"},
    {"nUSB - New folder", "nUSB - 新建文件夹", "nUSB - Nouveau dossier"},
    {"nUSB - Result", "nUSB - 结果", "nUSB - Résultat"},
    {"read-only", "只读", "lecture seule"},
    {"writable", "可写", "modifiable"},
};

void language_init(const char *path) {
    char value[5];
    FILE *file;
    size_t length;
    bool valid;
    unsigned i;
    current = (Language)ui_language_init();
    settings_path[0] = '\0';
    if (!path || !path[0] || strlen(path) >= sizeof(settings_path)) return;
    strcpy(settings_path, path);
    file = fopen(settings_path, "rb");
    if (!file) return;
    length = fread(value, 1, sizeof(value), file);
    valid = !ferror(file);
    if (fclose(file)) valid = false;
    if (!valid || !((length == 2) || (length == 3 && value[2] == '\n') ||
                   (length == 4 && value[2] == '\r' && value[3] == '\n'))) return;
    for (i = 0; i < LANGUAGE_COUNT; ++i) {
        if (!memcmp(value, codes[i], 2)) {
            current = (Language)i;
            return;
        }
    }
}

Language language_current(void) {
    return current;
}

bool language_select(Language language) {
    FILE *file;
    char value[3];
    bool saved;
    if ((unsigned)language >= LANGUAGE_COUNT) return false;
    current = language;
    if (!settings_path[0]) return false;
    file = fopen(settings_path, "wb");
    if (!file) return false;
    memcpy(value, codes[language], 2);
    value[2] = '\n';
    saved = fwrite(value, 1, sizeof(value), file) == sizeof(value);
    if (fflush(file)) saved = false;
    if (fclose(file)) saved = false;
    return saved;
}

const char *language_name(Language language) {
    return (unsigned)language < LANGUAGE_COUNT ? names[language] : "";
}

const char *language_text(const char *english) {
    size_t low = 0, high = sizeof(messages) / sizeof(messages[0]);
    if (!english || current == LANGUAGE_ENGLISH) return english;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        int order = strcmp(english, messages[middle].english);
        if (!order) return current == LANGUAGE_CHINESE ? messages[middle].chinese :
                                                        messages[middle].french;
        if (order < 0) high = middle;
        else low = middle + 1;
    }
    return english;
}
