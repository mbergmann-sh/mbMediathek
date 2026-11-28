// Creates start menu and desktop shortcuts for mbMediathek.
function Component()
{
}

Component.prototype.createOperations = function()
{
    component.createOperations();
    if (systemInfo.productType === "windows") {
        component.addOperation("CreateShortcut",
            "@TargetDir@/mbMediathek.exe",
            "@StartMenuDir@/mbMediathek.lnk",
            "workingDirectory=@TargetDir@",
            "iconPath=@TargetDir@/mbMediathek.exe", "iconId=0",
            "description=mbMediathek");
        component.addOperation("CreateShortcut",
            "@TargetDir@/mbMediathek-Wartung.exe",
            "@StartMenuDir@/mbMediathek deinstallieren - uninstall.lnk",
            "workingDirectory=@TargetDir@",
            "description=mbMediathek deinstallieren / uninstall");
        component.addOperation("CreateShortcut",
            "@TargetDir@/mbMediathek.exe",
            "@DesktopDir@/mbMediathek.lnk",
            "workingDirectory=@TargetDir@",
            "iconPath=@TargetDir@/mbMediathek.exe", "iconId=0",
            "description=mbMediathek");
    }
}
