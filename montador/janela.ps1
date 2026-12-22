# COMPILE SEU NFS MW: a janela do montador. Só mostra e pergunta; quem confere e monta é montar.py.
# Usa o que todo Windows 10 e 11 já tem (PowerShell 5.1 e WPF). Este arquivo precisa ficar em UTF-8 com BOM.
param([string]$Jogo = '')

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationFramework, PresentationCore, WindowsBase, System.Windows.Forms
$raiz = Split-Path (Split-Path $PSScriptRoot)
$python = Join-Path $raiz 'ferramentas\python\python.exe'
$trabalho = Join-Path $raiz 'trabalho'
$titulo = 'COMPILE SEU NFS MW'

trap {
  [System.Windows.MessageBox]::Show("A janela não abriu direito:`n$_", $titulo, 'OK', 'Error') | Out-Null
  exit 1
}

[xml]$xaml = @'
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        Title="COMPILE SEU NFS MW" Width="800" SizeToContent="Height" ResizeMode="CanMinimize" WindowStartupLocation="CenterScreen"
        Background="#14171A" Foreground="#E9ECEF" FontFamily="Segoe UI" FontSize="14" AllowDrop="True" UseLayoutRounding="True">
  <Window.TaskbarItemInfo><TaskbarItemInfo x:Name="Tarefa"/></Window.TaskbarItemInfo>
  <Window.Resources>
    <Style x:Key="Cartao" TargetType="Border">
      <Setter Property="Background" Value="#1E2328"/><Setter Property="CornerRadius" Value="6"/>
      <Setter Property="Padding" Value="18,12,18,12"/><Setter Property="Margin" Value="0,0,0,10"/>
    </Style>
    <Style x:Key="Passo" TargetType="TextBlock">
      <Setter Property="FontSize" Value="17"/><Setter Property="FontWeight" Value="SemiBold"/><Setter Property="Foreground" Value="#F5B324"/>
    </Style>
    <Style x:Key="Explica" TargetType="TextBlock">
      <Setter Property="TextWrapping" Value="Wrap"/><Setter Property="Foreground" Value="#B4BCC4"/><Setter Property="Margin" Value="0,2,0,8"/>
    </Style>
    <Style x:Key="Aviso" TargetType="TextBlock">
      <Setter Property="TextWrapping" Value="Wrap"/><Setter Property="FontSize" Value="13"/><Setter Property="Margin" Value="0,6,0,0"/>
      <Setter Property="MinHeight" Value="18"/>
    </Style>
    <Style TargetType="TextBox">
      <Setter Property="Background" Value="#0F1214"/><Setter Property="Foreground" Value="#E9ECEF"/><Setter Property="CaretBrush" Value="#E9ECEF"/>
      <Setter Property="BorderBrush" Value="#46505A"/><Setter Property="Padding" Value="8,6"/><Setter Property="VerticalContentAlignment" Value="Center"/>
    </Style>
    <Style TargetType="Button">
      <Setter Property="Background" Value="#38424C"/><Setter Property="Foreground" Value="#FFFFFF"/><Setter Property="Padding" Value="16,7"/>
      <Setter Property="Cursor" Value="Hand"/>
      <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="Button">
        <Border x:Name="B" Background="{TemplateBinding Background}" CornerRadius="4" Padding="{TemplateBinding Padding}" BorderThickness="2" BorderBrush="Transparent">
          <ContentPresenter HorizontalAlignment="Center" VerticalAlignment="Center"/></Border>
        <ControlTemplate.Triggers>
          <Trigger Property="IsMouseOver" Value="True"><Setter TargetName="B" Property="Opacity" Value="0.88"/></Trigger>
          <Trigger Property="IsKeyboardFocused" Value="True"><Setter TargetName="B" Property="BorderBrush" Value="#FFFFFF"/></Trigger>
          <Trigger Property="IsEnabled" Value="False"><Setter TargetName="B" Property="Opacity" Value="0.4"/></Trigger>
        </ControlTemplate.Triggers></ControlTemplate></Setter.Value></Setter>
    </Style>
  </Window.Resources>
  <ScrollViewer VerticalScrollBarVisibility="Auto"><StackPanel Margin="22,12,22,12">
    <TextBlock Text="COMPILE SEU NFS MW" FontSize="30" FontWeight="Black" FontStyle="Italic" Foreground="#FFFFFF"/>
    <TextBlock Style="{StaticResource Explica}" Margin="0,2,0,10"
      Text="Transforma o seu Need for Speed: Most Wanted de PC (2005) em um port para o console portátil. Não instala nada e não precisa de internet."/>

    <Border Style="{StaticResource Cartao}"><StackPanel>
      <TextBlock Style="{StaticResource Passo}" Text="1. Onde está o jogo"/>
      <TextBlock Style="{StaticResource Explica}" Text="Escolha a pasta em que o jogo está instalado, a que tem o arquivo speed.exe (versão 1.3). Ela só é lida: nada nela muda. Também dá para arrastar a pasta para esta janela."/>
      <DockPanel><Button x:Name="ProcurarJogo" DockPanel.Dock="Right" Margin="8,0,0,0" Content="Procurar..." AutomationProperties.Name="Procurar a pasta do jogo"/>
        <TextBox x:Name="Jogo" AutomationProperties.Name="Pasta do jogo"/></DockPanel>
      <TextBlock x:Name="AvisoJogo" Style="{StaticResource Aviso}"/>
    </StackPanel></Border>

    <Border Style="{StaticResource Cartao}"><StackPanel>
      <TextBlock Style="{StaticResource Passo}" Text="2. Onde salvar"/>
      <TextBlock Style="{StaticResource Explica}" Text="Escolha o cartão SD do console para já deixar o jogo na pasta ports. Ou escolha uma pasta do PC e copie para o cartão depois. São cerca de 3 GB."/>
      <DockPanel><Button x:Name="ProcurarSaida" DockPanel.Dock="Right" Margin="8,0,0,0" Content="Procurar..." AutomationProperties.Name="Procurar onde salvar"/>
        <TextBox x:Name="Saida" AutomationProperties.Name="Pasta de saída"/></DockPanel>
      <TextBlock x:Name="AvisoSaida" Style="{StaticResource Aviso}"/>
    </StackPanel></Border>

    <Border Style="{StaticResource Cartao}"><StackPanel>
      <TextBlock Style="{StaticResource Passo}" Text="3. Compilar"/>
      <TextBlock x:Name="Explicacao" Style="{StaticResource Explica}" Text="Leva cerca de 8 minutos em um PC de 6 núcleos e mais tempo em PCs simples. Você pode continuar usando o computador. Se parar no meio, ele continua de onde estava."/>
      <UniformGrid Columns="4" Margin="0,0,0,6">
        <TextBlock x:Name="E1" Text="Conferir o jogo"/><TextBlock x:Name="E2" Text="Traduzir"/>
        <TextBlock x:Name="E3" Text="Compilar"/><TextBlock x:Name="E4" Text="Salvar"/>
      </UniformGrid>
      <ProgressBar x:Name="Barra" Height="16" Maximum="100" Background="#0F1214" Foreground="#F5B324" BorderBrush="#46505A" AutomationProperties.Name="Progresso"/>
      <DockPanel Margin="0,6,0,10"><TextBlock x:Name="Tempo" DockPanel.Dock="Right" Foreground="#B4BCC4"/>
        <TextBlock x:Name="Situacao" TextWrapping="Wrap" MinHeight="20"/></DockPanel>
      <DockPanel>
        <Button x:Name="Detalhes" DockPanel.Dock="Right" Content="Ver detalhes" Visibility="Collapsed"/>
        <StackPanel Orientation="Horizontal">
          <Button x:Name="Compilar" Content="COMPILAR" FontWeight="Bold" FontSize="15" Background="#F5B324" Foreground="#14171A" Padding="28,8" IsEnabled="False"/>
          <Button x:Name="Cancelar" Content="Parar" Margin="8,0,0,0" Visibility="Collapsed"/>
          <Button x:Name="Abrir" Content="Abrir a pasta" Margin="8,0,0,0" Visibility="Collapsed"/>
        </StackPanel></DockPanel>
    </StackPanel></Border>

    <TextBlock Style="{StaticResource Explica}" FontSize="12.5" Margin="0,2,0,0"
      Text="Testado no RG52 Mini (RK3562) com ROCKNIX. Pode funcionar em outros consoles Rockchip com ROCKNIX ou dArkOS, sem garantia. Aparelhos com 1 GB de memória, como o R36S, provavelmente não rodam bem. O resultado contém código do seu jogo: é para o seu uso, não distribua."/>
  </StackPanel></ScrollViewer>
</Window>
'@

$janela = [Windows.Markup.XamlReader]::Load((New-Object System.Xml.XmlNodeReader $xaml))
$ui = @{}
foreach ($n in $xaml.SelectNodes('//*[@*[local-name()="Name"]]')) {
  $nome = $n.GetAttribute('Name', 'http://schemas.microsoft.com/winfx/2006/xaml')
  if ($nome -and $nome -ne 'B') { $ui[$nome] = $janela.FindName($nome) }
}
$janela.MaxHeight = [System.Windows.SystemParameters]::WorkArea.Height

# O ícone: um chip com uma seta, desenhado aqui mesmo
$traco = [Windows.Media.Geometry]::Parse('M6,2 h20 a4,4 0 0 1 4,4 v20 a4,4 0 0 1 -4,4 h-20 a4,4 0 0 1 -4,-4 v-20 a4,4 0 0 1 4,-4 Z M13,7 v10 h-5 l8,9 l8,-9 h-5 v-10 Z')
$desenho = New-Object Windows.Media.DrawingVisual
$c = $desenho.RenderOpen(); $c.PushTransform((New-Object Windows.Media.ScaleTransform 2, 2))
$c.DrawGeometry(([Windows.Media.BrushConverter]::new().ConvertFrom('#F5B324')), $null, $traco); $c.Close()
$imagem = New-Object Windows.Media.Imaging.RenderTargetBitmap 64, 64, 96, 96, ([Windows.Media.PixelFormats]::Pbgra32)
$imagem.Render($desenho); $janela.Icon = $imagem

$verde, $vermelho, $claro, $apagado = '#7BD88F', '#FF8A80', '#E9ECEF', '#7C8791'
$script:conferencia = $null    # o processo que confere as pastas
$script:montagem = $null       # o processo que monta
$script:conferirEm = $null     # hora de conferir de novo, um pouco depois da última tecla
$script:servem = $false
$script:destino = ''
$script:inicio = $null

function Set-Texto($campo, $texto, $cor) { $ui[$campo].Text = $texto; $ui[$campo].Foreground = $cor }

function Set-Etapa([int]$n, [bool]$fim = $false) {
  foreach ($i in 1..4) {
    $e = $ui["E$i"]
    $e.FontWeight = if ($i -eq $n -and -not $fim) { 'Bold' } else { 'Normal' }
    $e.Foreground = if ($i -lt $n -or $fim) { $verde } elseif ($i -eq $n) { '#F5B324' } else { $apagado }
  }
}

function Set-Barra($valor, $estado = 'Normal') {
  $ui.Barra.Value = $valor
  $ui.Tarefa.ProgressValue = $valor / 100
  $ui.Tarefa.ProgressState = $estado
}

# Abre montar.py sem janela preta. As pastas vão em um arquivo, para acentos e aspas não atrapalharem.
function Start-Montador($modo, $arquivo) {
  New-Item -ItemType Directory -Force $trabalho | Out-Null
  $pedido = @{ jogo = $ui.Jogo.Text; saida = $ui.Saida.Text } | ConvertTo-Json
  [IO.File]::WriteAllText((Join-Path $trabalho $arquivo), $pedido, (New-Object Text.UTF8Encoding $false))
  $i = New-Object Diagnostics.ProcessStartInfo $python, "-u port\montador\montar.py $modo trabalho\$arquivo"
  $i.WorkingDirectory = $raiz; $i.UseShellExecute = $false; $i.CreateNoWindow = $true; $i.RedirectStandardOutput = $true
  $p = [Diagnostics.Process]::Start($i)
  @{ Processo = $p; Linha = $p.StandardOutput.ReadLineAsync(); Acabou = $false }
}

# As linhas JSON que já chegaram, sem esperar pelas outras
function Read-Novidade($m) {
  while (-not $m.Acabou -and $m.Linha.IsCompleted) {
    $texto = $m.Linha.Result
    if ($null -eq $texto) { $m.Acabou = $true; break }
    $m.Linha = $m.Processo.StandardOutput.ReadLineAsync()
    try { $texto | ConvertFrom-Json } catch { }
  }
}

function Stop-Montador($m) {
  if ($m -and -not $m.Processo.HasExited) {
    $i = New-Object Diagnostics.ProcessStartInfo 'taskkill.exe', "/F /T /PID $($m.Processo.Id)"
    $i.UseShellExecute = $false; $i.CreateNoWindow = $true
    [Diagnostics.Process]::Start($i).WaitForExit(10000) | Out-Null
  }
}

function Request-Conferencia {
  $script:servem = $false
  $ui.Compilar.IsEnabled = $false
  $script:conferirEm = (Get-Date).AddMilliseconds(400)
}

function Show-Conferencia($r) {
  $script:servem = $r.jogo_ok -and $r.saida_ok
  if ($ui.Jogo.Text.Trim()) { Set-Texto AvisoJogo $r.jogo $(if ($r.jogo_ok) { $verde } else { $vermelho }) } else { Set-Texto AvisoJogo '' $claro }
  if (-not $ui.Saida.Text.Trim()) { Set-Texto AvisoSaida '' $claro }
  elseif ($r.saida) { Set-Texto AvisoSaida $r.saida $vermelho }
  else { Set-Texto AvisoSaida "Vai salvar em $($r.destino)" $(if ($r.saida_ok) { $verde } else { $claro }) }
  $ui.Compilar.IsEnabled = $script:servem
}

function Set-Montando([bool]$sim) {
  foreach ($c in 'Jogo', 'Saida', 'ProcurarJogo', 'ProcurarSaida') { $ui[$c].IsEnabled = -not $sim }
  $ui.Compilar.Visibility = if ($sim) { 'Collapsed' } else { 'Visible' }
  $ui.Cancelar.Visibility = if ($sim) { 'Visible' } else { 'Collapsed' }
  $ui.Cancelar.Margin = if ($sim) { '0' } else { '8,0,0,0' }
}

function Complete-Montagem($texto, $cor, $estado) {
  $script:montagem = $null
  Set-Montando $false
  Set-Texto Situacao $texto $cor
  $ui.Tarefa.ProgressState = $estado
  $ui.Detalhes.Visibility = 'Visible'
}

# A escolha de pasta do Explorador (com barra de endereço); se este Windows não deixar, a antiga, em árvore
function Select-Pasta($texto, $atual) {
  $dono = (New-Object System.Windows.Interop.WindowInteropHelper $janela).Handle
  try {
    $d = New-Object System.Windows.Forms.OpenFileDialog
    $d.Title = $texto; $d.CheckFileExists = $false
    if ($atual -and (Test-Path -LiteralPath $atual -PathType Container)) { $d.InitialDirectory = $atual }
    $tudo = [Reflection.BindingFlags]'Instance,Public,NonPublic,Static'
    $forms = [System.Windows.Forms.FileDialog].Assembly
    $ifd = $forms.GetType('System.Windows.Forms.FileDialogNative+IFileDialog')
    $v = [System.Windows.Forms.OpenFileDialog].GetMethod('CreateVistaDialog', $tudo).Invoke($d, @())
    [System.Windows.Forms.OpenFileDialog].GetMethod('OnBeforeVistaDialog', $tudo).Invoke($d, @($v)) | Out-Null
    $opcoes = [System.Windows.Forms.FileDialog].GetMethod('get_Options', $tudo).Invoke($d, @())
    $ifd.GetMethod('SetOptions', $tudo).Invoke($v, @([uint32]([uint32]$opcoes -bor 0x20))) | Out-Null   # FOS_PICKFOLDERS
    if ($ifd.GetMethod('Show', $tudo).Invoke($v, @($dono)) -ne 0) { return $null }
    $args1 = @($null)
    $ifd.GetMethod('GetResult', $tudo).Invoke($v, $args1) | Out-Null
    $item = $forms.GetType('System.Windows.Forms.FileDialogNative+IShellItem')
    $args2 = @([Enum]::ToObject($forms.GetType('System.Windows.Forms.FileDialogNative+SIGDN'), [uint32]2147844096), $null)
    $item.GetMethod('GetDisplayName', $tudo).Invoke($args1[0], $args2) | Out-Null
    return $args2[1]
  } catch {
    $f = New-Object System.Windows.Forms.FolderBrowserDialog
    $f.Description = $texto; $f.SelectedPath = $atual
    if ($f.ShowDialog() -eq 'OK') { return $f.SelectedPath }
    return $null
  }
}

$ui.Jogo.Add_TextChanged({ Request-Conferencia })
$ui.Saida.Add_TextChanged({ Request-Conferencia })
$ui.ProcurarJogo.Add_Click({ $p = Select-Pasta 'Escolha a pasta do jogo (a que tem o speed.exe)' $ui.Jogo.Text; if ($p) { $ui.Jogo.Text = $p } })
$ui.ProcurarSaida.Add_Click({ $p = Select-Pasta 'Escolha o cartão SD ou a pasta onde salvar' $ui.Saida.Text; if ($p) { $ui.Saida.Text = $p } })

$soltar = {
  param($quem, $e)
  $e.Handled = $true
  $e.Effects = if ($script:montagem) { 'None' } else { 'Copy' }
}
$janela.Add_PreviewDragOver($soltar)
$janela.Add_PreviewDrop({
  param($quem, $e)
  $e.Handled = $true
  $a = $e.Data.GetData([System.Windows.DataFormats]::FileDrop)
  if ($a -and -not $script:montagem) {
    $p = $a[0]
    if (Test-Path -LiteralPath $p -PathType Leaf) { $p = Split-Path -LiteralPath $p }
    $ui.Jogo.Text = $p
  }
})

$ui.Compilar.Add_Click({
  if (-not $script:servem) { return }
  $script:inicio = Get-Date
  Set-Montando $true
  $ui.Abrir.Visibility = 'Collapsed'; $ui.Detalhes.Visibility = 'Collapsed'
  Set-Etapa 1; Set-Barra 0
  Set-Texto Situacao 'Começando...' $claro
  $script:montagem = Start-Montador '--janela' 'pedido.json'
})

$ui.Cancelar.Add_Click({
  Stop-Montador $script:montagem
  Complete-Montagem 'Parado. O que já foi feito está guardado: clique em COMPILAR para continuar.' $claro 'Paused'
})

$ui.Abrir.Add_Click({ if (Test-Path -LiteralPath $script:destino) { Start-Process explorer.exe "`"$($script:destino)`"" } })
$ui.Detalhes.Add_Click({ $l = Join-Path $raiz 'montador.log'; if (Test-Path -LiteralPath $l) { Start-Process notepad.exe "`"$l`"" } })

$frases = @{ 1 = 'Conferindo o jogo'; 2 = 'Traduzindo o programa do jogo para o console'; 3 = 'Compilando'; 4 = 'Salvando o jogo' }
$relogio = New-Object System.Windows.Threading.DispatcherTimer
$relogio.Interval = [TimeSpan]::FromMilliseconds(200)
$relogio.Add_Tick({
  if ($script:conferirEm -and (Get-Date) -ge $script:conferirEm -and -not $script:montagem) {
    $script:conferirEm = $null
    Stop-Montador $script:conferencia
    $script:conferencia = Start-Montador '--conferir' 'conferir.json'
  }
  if ($script:conferencia) {
    $c = $script:conferencia
    foreach ($r in @(Read-Novidade $c)) { if (-not $script:conferirEm) { Show-Conferencia $r } }
    if ($c.Acabou) { $script:conferencia = $null }
  }
  $m = $script:montagem
  if (-not $m) { return }
  $t = (Get-Date) - $script:inicio
  $ui.Tempo.Text = '{0}:{1:00}' -f [int][Math]::Floor($t.TotalMinutes), $t.Seconds
  foreach ($r in @(Read-Novidade $m)) {
    if ($r.erro) {
      Complete-Montagem "Não deu certo. $($r.erro)" $vermelho 'Error'
      return
    }
    if ($r.pronto) {
      $script:destino = $r.pronto
      Set-Etapa 4 $true; Set-Barra 100
      $passo = if ((Split-Path $r.pronto -Leaf) -eq 'ports') { 'Ejete o cartão com segurança, coloque no console e abra NFSMW na lista de ports.' }
               else { 'Agora copie tudo o que está nessa pasta para a pasta ports (ou roms\ports) do cartão e abra NFSMW no console.' }
      Complete-Montagem "Pronto! $passo" $verde 'None'
      $ui.Abrir.Visibility = 'Visible'
      return
    }
    Set-Etapa $r.etapa; Set-Barra $r.total
    $detalhe = if ($r.texto) { ": $($r.texto)" } else { '' }
    Set-Texto Situacao "$($frases[[int]$r.etapa])$detalhe" $claro
  }
  if ($m.Acabou) { Complete-Montagem 'O programa parou sem avisar o motivo. Clique em COMPILAR para continuar; se repetir, veja os detalhes.' $vermelho 'Error' }
})

$janela.Add_Closing({
  param($quem, $e)
  if ($script:montagem) {
    $r = [System.Windows.MessageBox]::Show($janela, "Ainda está compilando. Quer parar e fechar?`nDepois ele continua de onde parou.", $titulo, 'YesNo', 'Question')
    if ($r -ne 'Yes') { $e.Cancel = $true; return }
  }
  $relogio.Stop()
  Stop-Montador $script:montagem
  Stop-Montador $script:conferencia
})

# As pastas da última vez, e a pasta arrastada para cima do .bat
$ultimo = Join-Path $trabalho 'pedido.json'
if (Test-Path -LiteralPath $ultimo) {
  try { $u = [IO.File]::ReadAllText($ultimo) | ConvertFrom-Json; $ui.Jogo.Text = $u.jogo; $ui.Saida.Text = $u.saida } catch { }
}
if (-not $ui.Saida.Text) { $ui.Saida.Text = Join-Path $raiz 'pronto' }
if ($Jogo) { $ui.Jogo.Text = $Jogo.Trim('"') }
Set-Etapa 0
$relogio.Start()
$janela.ShowDialog() | Out-Null
