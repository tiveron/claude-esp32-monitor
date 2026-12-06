' Inicia o serviço do Claude Monitor sem abrir janela. Usado pelo atalho na pasta Inicializar.
Set fso = CreateObject("Scripting.FileSystemObject")
dir = fso.GetParentFolderName(WScript.ScriptFullName)
Set sh = CreateObject("WScript.Shell")
sh.CurrentDirectory = dir
sh.Run "cmd /c node server.mjs >> data\server.log 2>&1", 0, False
