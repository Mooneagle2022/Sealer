#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

inline bool english = false;

inline const QMap<QString, QString> &translations()
{
    static const QMap<QString, QString> values{
        {QStringLiteral("Sealer 加密包 (*.sealer);;所有文件 (*)"), QStringLiteral("Sealer packages (*.sealer);;All files (*)")},
        {QStringLiteral("Sealer  |  本地文件时间封存"), QStringLiteral("Sealer  |  Local file time lock")},
        {QStringLiteral("设置(&S)"), QStringLiteral("&Settings")},
        {QStringLiteral("语言"), QStringLiteral("Language")},
        {QStringLiteral("时区…"), QStringLiteral("Time zone…")},
        {QStringLiteral("选择时区"), QStringLiteral("Select time zone")},
        {QStringLiteral("时区"), QStringLiteral("Time zone")},
        {QStringLiteral("北京时间 (UTC+08:00)"), QStringLiteral("Beijing time (UTC+08:00)")},
        {QStringLiteral("解锁时间按所选时区解析；仅填写日期时按当天 00:00 处理。"), QStringLiteral("Unlock times use the selected time zone. A date without a time means 00:00.")},
        {QStringLiteral("确定"), QStringLiteral("OK")},
        {QStringLiteral("取消"), QStringLiteral("Cancel")},
        {QStringLiteral("帮助(&H)"), QStringLiteral("&Help")},
        {QStringLiteral("快速上手"), QStringLiteral("Getting started")},
        {QStringLiteral("信标与离线恢复"), QStringLiteral("Beacons and offline recovery")},
        {QStringLiteral("公钥、私钥与备用恢复"), QStringLiteral("Public keys, private keys and backup recovery")},
        {QStringLiteral("公钥与备用恢复"), QStringLiteral("Keys and backup recovery")},
        {QStringLiteral("常见问题"), QStringLiteral("FAQ")},
        {QStringLiteral("封存"), QStringLiteral("Seal")},
        {QStringLiteral("恢复"), QStringLiteral("Restore")},
        {QStringLiteral("无法启动加密核心，请确认 sealer-core.exe 与 Sealer.exe 位于同一目录。"), QStringLiteral("Cannot start the encryption core. Place sealer-core.exe beside Sealer.exe.")},
        {QStringLiteral("加密核心异常退出。"), QStringLiteral("The encryption core exited unexpectedly.")},
        {QStringLiteral("加密核心没有返回完成状态。"), QStringLiteral("The encryption core did not report completion.")},
        {QStringLiteral("已选择加密包，请确认恢复目录。"), QStringLiteral("Package selected. Check the restore directory.")},
        {QStringLiteral("已选择原件，请确认解锁时间。"), QStringLiteral("Source selected. Check the unlock time.")},
        {QStringLiteral("Sealer 使用帮助"), QStringLiteral("Sealer Help")},
        {QStringLiteral("关闭"), QStringLiteral("Close")},
        {QStringLiteral("文件"), QStringLiteral("File")},
        {QStringLiteral("文件夹"), QStringLiteral("Folder")},
        {QStringLiteral("浏览"), QStringLiteral("Browse")},
        {QStringLiteral("开始封存"), QStringLiteral("Start sealing")},
        {QStringLiteral("YYYYMMDD 或 YYYY-MM-DD HH:mm"), QStringLiteral("YYYYMMDD or YYYY-MM-DD HH:mm")},
        {QStringLiteral("托管公钥（age1…）"), QStringLiteral("Custodian public key (age1…)")},
        {QStringLiteral("托管方保管私钥并在到期后公开。不同发布时间应使用不同的公钥。"), QStringLiteral("The custodian keeps the private key and publishes it when due. Use different keys for different release times.")},
        {QStringLiteral("将一个文件或文件夹拖到窗口"), QStringLiteral("Drop a file or folder here")},
        {QStringLiteral("选择原件后自动填写"), QStringLiteral("Filled automatically after selecting a source")},
        {QStringLiteral("备用恢复"), QStringLiteral("Backup recovery")},
        {QStringLiteral("原件"), QStringLiteral("Source")},
        {QStringLiteral("加密包"), QStringLiteral("Package")},
        {QStringLiteral("解锁时间"), QStringLiteral("Unlock time")},
        {QStringLiteral("日历"), QStringLiteral("Calendar")},
        {QStringLiteral("时钟"), QStringLiteral("Clock")},
        {QStringLiteral("选择解锁时间"), QStringLiteral("Choose unlock time")},
        {QStringLiteral("小时"), QStringLiteral("Hour")},
        {QStringLiteral("分钟"), QStringLiteral("Minute")},
        {QStringLiteral("该时间在所选时区不存在"), QStringLiteral("This time does not exist in the selected time zone.")},
        {QStringLiteral("选择解锁日期"), QStringLiteral("Choose unlock date")},
        {QStringLiteral("北京时间"), QStringLiteral("Beijing time")},
        {QStringLiteral("计划解锁（%1，%2）：%3"), QStringLiteral("Scheduled unlock (%1, %2): %3")},
        {QStringLiteral("同一时刻（UTC）：%1"), QStringLiteral("Same time in UTC: %1")},
        {QStringLiteral("托管公钥"), QStringLiteral("Custodian public key")},
        {QStringLiteral("请填写托管公钥，或取消勾选备用恢复。"), QStringLiteral("Enter the custodian public key or uncheck Backup recovery.")},
        {QStringLiteral("选择原文件"), QStringLiteral("Select source file")},
        {QStringLiteral("选择原文件夹"), QStringLiteral("Select source folder")},
        {QStringLiteral("保存加密包"), QStringLiteral("Save package")},
        {QStringLiteral("开始恢复"), QStringLiteral("Start restoring")},
        {QStringLiteral("在线获取 Quicknet 信标"), QStringLiteral("Fetch Quicknet beacon online")},
        {QStringLiteral("使用已保存的信标"), QStringLiteral("Use a saved beacon")},
        {QStringLiteral("使用托管方发布的恢复私钥"), QStringLiteral("Use the custodian's released private key")},
        {QStringLiteral("将一个 .sealer 加密包拖到窗口"), QStringLiteral("Drop a .sealer package here")},
        {QStringLiteral("恢复至"), QStringLiteral("Restore to")},
        {QStringLiteral("解锁方式"), QStringLiteral("Unlock method")},
        {QStringLiteral("信标或私钥"), QStringLiteral("Beacon or private key")},
        {QStringLiteral("打开加密包"), QStringLiteral("Open package")},
        {QStringLiteral("选择恢复目录"), QStringLiteral("Select restore directory")},
        {QStringLiteral("打开信标或恢复私钥"), QStringLiteral("Open beacon or private key")},
        {QStringLiteral("请输入 YYYYMMDD 或 YYYY-MM-DD HH:mm，仅填日期按 00:00 解锁。"), QStringLiteral("Enter YYYYMMDD or YYYY-MM-DD HH:mm. Dates alone unlock at 00:00.")},
        {QStringLiteral(" · 请选择未来时间"), QStringLiteral(" · Choose a future time")},
        {QStringLiteral("解锁时间已更改，旧托管公钥已清除。如需备用恢复，请填写对应新时间的公钥。"), QStringLiteral("Unlock time changed; the old custodian key was cleared. Enter the public key for the new time if needed.")},
        {QStringLiteral("请选择原件和加密包路径，并输入未来的有效日期或时间。"), QStringLiteral("Select source and package paths and enter a valid future date or time.")},
        {QStringLiteral("确认封存"), QStringLiteral("Confirm sealing")},
        {QStringLiteral("加密包保存并通过校验后将删除原件。"), QStringLiteral("The source will be deleted after the package is saved and verified.")},
        {QStringLiteral("此包仅依赖 Quicknet。目标信标若未发布，将无法恢复。"), QStringLiteral("This package relies on Quicknet. If the target beacon is never published, recovery is impossible.")},
        {QStringLiteral("请选择加密包、恢复目录和所需的解锁文件。"), QStringLiteral("Select a package, restore directory, and required unlock file.")},
        {QStringLiteral("正在启动…"), QStringLiteral("Starting…")},
        {QStringLiteral("目标信标时间（%1，%2）：%3"), QStringLiteral("Target beacon time (%1, %2): %3")},
        {QStringLiteral("未获得第 %1 轮信标。"), QStringLiteral("Could not obtain beacon round %1.")},
        {QStringLiteral("信标可能尚未发布，或暂时无法连接信标入口。\n详情：%1"),
         QStringLiteral("The beacon may not have been published, or the endpoint may be temporarily unreachable.\nDetails: %1")},
        {QStringLiteral("操作提示"), QStringLiteral("Operation notice")},
        {QStringLiteral("有 %1 项未完成，可展开查看路径和原因。"), QStringLiteral("%1 item(s) could not be completed. Expand details for paths and reasons.")},
        {QStringLiteral("就绪"), QStringLiteral("Ready")},
        {QStringLiteral("封存成功后删除原件"), QStringLiteral("Delete source after successful sealing")},
        {QStringLiteral("保存公开信标，供以后离线恢复"), QStringLiteral("Save public beacon for offline recovery")}
    };
    return values;
}

inline QString uiText(const QString &source)
{
    return english ? translations().value(source, source) : source;
}

inline QString translatedText(const QString &current)
{
    if (english)
        return uiText(current);
    for (auto it = translations().cbegin(); it != translations().cend(); ++it)
        if (it.value() == current)
            return it.key();
    return current;
}

inline QString englishHelp(int topic)
{
    static const QStringList pages{
        QStringLiteral(R"HELP(
            <h2>A safe that opens when the time arrives</h2>
            <p>Sealer encrypts a file or folder into a <b>.sealer package</b>. Restore extracts the original files locally.</p>
            <h3>Getting started</h3>
            <ol><li>On Seal, select the source and package destination.</li>
            <li>Enter a future unlock time, such as 2026-12-03 14:30. Times use the zone selected in Settings → Time zone; the default is Beijing time (UTC+08:00). A date alone means 00:00.</li>
            <li>Leave Backup recovery unchecked unless you have arranged an independent custodian.</li>
            <li>Click Start sealing and keep the generated package safe.</li>
            <li>When due, select the package and restore directory, choose Fetch Quicknet beacon online, then Start restoring.</li></ol>
            <p>Keep Save public beacon enabled. The beacon is saved in the restore directory as package-name.beacon.json for future offline use.</p>
            <h3>Before sealing</h3>
            <p><b>Anyone holding the package can restore it after its beacon is published.</b> Files and packages stay on your computer.</p>
            <p>Delete source removes the original after saving and verifying the package. Ordinary deletion may leave disk remnants or backups.</p>
            <p>If the target beacon is never published and no backup recovery was configured, recovery is impossible. Arrange independent custody before deleting the only original of important files.</p>
        )HELP"),
        QStringLiteral(R"HELP(
            <h2>Beacons: unlock material published at a scheduled time</h2>
            <p>Quicknet publishes public data every 3 seconds. Each publication has a round number. Sealer chooses the first round no earlier than your requested time and requires that exact round to restore.</p>
            <h3>Fetch Quicknet beacon online</h3><p>When due, Sealer downloads and verifies the required beacon, then restores locally. This is the usual choice.</p>
            <h3>Use a saved beacon</h3><p>Select the matching <b>.beacon.json</b> file from an earlier online restore to work offline.</p>
            <p><b>Keep both package and beacon.</b> The beacon contains no original files and cannot replace the package. Only packages using the same round can share a beacon.</p>
            <h3>Is the beacon secret? Can I save it in advance?</h3>
            <p>Beacons are public. You can obtain the target beacon only after the network publishes it. Changing your computer clock cannot produce a future beacon.</p>
            <p>A saved beacon helps when you later lose network access. It cannot help if the target round was never published.</p>
        )HELP"),
        QStringLiteral(R"HELP(
            <h2>Backup recovery: ask a trusted custodian to hold a key</h2>
            <p>You arrange the custodian yourself. Sealer does not provide custody, scheduled key publication, or renewals.</p>
            <h3>Public and private keys</h3><p>A <b>public key</b> starts with <b>age1…</b> and adds a backup unlock route. You can share it; it cannot decrypt files.</p>
            <p>The <b>private key</b> unlocks that route. Anyone holding it and the package can restore the files, even before the scheduled time.</p>
            <h3>How to arrange custody</h3><ol><li>Agree on the private key release time.</li>
            <li>The custodian generates a key on their computer, keeps the private key, and gives you only the public key.</li>
            <li>On the Seal tab, check Backup recovery and enter the public key in the field to its right.</li>
            <li>After release, choose Use the custodian's released private key, then open that key file for offline recovery.</li></ol>
            <p>Custodian command (choose a secure output path on a filesystem supporting access controls, such as NTFS):</p><pre>sealer-core.exe keygen --output D:\Custody\release.agekey</pre>
            <h3>Tradeoffs</h3><p>The backup private key works even if Quicknet never publishes the beacon. Either route is sufficient; both are not required.</p>
            <p><b>The private key holder can decrypt early.</b> You must trust the custodian to honor the release time. Keeping the private key yourself also lets you open the package early.</p>
            <p>Use different keys for different release times. Publishing one private key opens every package using its public key. Existing packages cannot gain backup recovery by entering a key later. Changing the unlock instant clears the old public key.</p>
        )HELP"),
        QStringLiteral(R"HELP(
            <h2>Common questions</h2><h3>Why can't I restore when the time arrives?</h3>
            <p>Check the target beacon time and the selected time zone. Online restore requires access to a beacon endpoint. Connection failure does not mean the package is damaged; retry later or use the matching saved beacon.</p>
            <p>If the beacon is never published, only a backup private key configured during sealing offers another route. Sealer cannot recreate missing beacons or keys.</p>
            <h3>Which saved beacon file should I choose?</h3><p>The .beacon.json saved during an earlier online restore of this package. Sealer verifies its network, round, and signature.</p>
            <h3>What if I have no custodian?</h3><p>Leave Backup recovery unchecked. Normal recovery uses Quicknet. Do not enter a password, a random public key, or a private key.</p>
            <h3>I forgot my password</h3><p>Sealer does not use a personal unlock password. Normal recovery needs the matching beacon; backup recovery needs the private key matching the public key used during sealing.</p>
            <h3>Can changing the computer clock unlock early?</h3><p>No. The actual published beacon is required. A backup private key can decrypt early.</p>
            <h3>Will restore overwrite files?</h3><p>No. If a file or folder with the same name already exists, select an empty directory.</p>
            <h3>Can a beacon or private key recover a lost package?</h3><p>No. They are unlock material; original file contents are in the .sealer package. Back up the package.</p>
        )HELP")
    };
    return pages.value(topic);
}
