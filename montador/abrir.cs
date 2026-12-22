// "COMPILE SEU NFS MW.exe": abre a janela (janela.ps1) sem mostrar a tela preta. É só isso que ele faz.
// Compilado por empacotar.py com o csc.exe que já vem no Windows.
using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

[assembly: AssemblyTitle("COMPILE SEU NFS MW")]
[assembly: AssemblyProduct("COMPILE SEU NFS MW")]
[assembly: AssemblyDescription("COMPILE SEU NFS MW")]
[assembly: AssemblyVersion("1.0.0.0")]

static class Abrir
{
    const string Titulo = "COMPILE SEU NFS MW";

    [STAThread]
    static int Main(string[] args)
    {
        string raiz = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
        string janela = Path.Combine(raiz, @"port\montador\janela.ps1");
        if (!File.Exists(janela) || !File.Exists(Path.Combine(raiz, @"ferramentas\python\python.exe")))
        {
            MessageBox.Show("Extraia o zip inteiro para uma pasta e abra este programa de dentro dela.", Titulo,
                            MessageBoxButtons.OK, MessageBoxIcon.Information);
            return 1;
        }
        // a pasta do jogo, quando ela é solta em cima do ícone
        string jogo = args.Length > 0 ? args[0].TrimEnd('\\') : "";
        ProcessStartInfo i = new ProcessStartInfo();
        i.FileName = Path.Combine(Environment.SystemDirectory, @"WindowsPowerShell\v1.0\powershell.exe");
        i.Arguments = "-NoProfile -ExecutionPolicy Bypass -STA -File \"" + janela + "\" \"" + jogo + "\"";
        i.WorkingDirectory = raiz;
        i.UseShellExecute = false;
        i.CreateNoWindow = true;
        try { Process.Start(i); }
        catch (Exception e)
        {
            MessageBox.Show("O Windows não deixou abrir a janela:\n" + e.Message, Titulo, MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
        return 0;
    }
}
