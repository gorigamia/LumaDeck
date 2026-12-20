![LumaDeck — Monitor de captura USB para Windows](assets/banner.svg)

<p align="center"><a href="https://github.com/gorigamia/LumaDeck/releases/latest/download/LumaDeck-Windows-x64.zip"><strong>Baixar para Windows x64</strong></a> · <a href="#como-usar-com-o-obs-studio">Configurar o OBS</a> · <a href="#atalhos">Atalhos</a></p>

O **LumaDeck** mostra o vídeo do seu console ou de outro PC em uma janela que pode ocupar a tela inteira. Ajuste a imagem enquanto joga e envie ao OBS apenas o vídeo e o áudio do aplicativo.

## Primeiros passos

1. Conecte a saída HDMI do console à placa de captura e ligue a placa à porta USB do PC.
2. Extraia o ZIP e abra **LumaDeck.exe**. A versão portátil dispensa instalação.
3. Se a imagem não aparecer, feche outros programas que estejam usando a placa. Clique com o botão direito, escolha **Entrada de vídeo** e pressione **R** para reconectar.
4. Pressione **A** para ajustar brilho, contraste, saturação, nitidez e volume. Use **Restaurar padrões** para voltar à imagem original.

O programa salva os cinco ajustes em `%LOCALAPPDATA%\VisorUSB\ajustes.ini`, mantendo a compatibilidade com a versão anterior, Visor. O executável ainda não tem assinatura digital.

## Como usar com o OBS Studio

**Console → placa USB → LumaDeck → OBS Studio**

1. Abra o LumaDeck e confirme que há imagem e som. Deixe a janela aberta, sem minimizar.
2. No OBS, use **Coleção de cenas → Importar** e selecione **LumaDeck_Mono.json** da pasta extraída.
3. Selecione a coleção **LumaDeck Mono** e a cena **Console**. Confira a prévia e o medidor de áudio.
4. Para ajustar a imagem à sua tela de saída, selecione **LumaDeck - Imagem** e use **Ctrl + F**.

A coleção usa **Captura de janela** para o vídeo e **Captura de áudio de aplicativo** para o som. Para aproveitar uma cena existente, adicione essas duas fontes e escolha **LumaDeck.exe** nas duas. Deixe a captura de áudio da própria janela desativada. Se ouvir eco, verifique se o áudio da área de trabalho também está entrando na mixagem.

O volume e o mudo do LumaDeck afetam o som recebido pelo OBS. Para alterar apenas o nível da transmissão, ajuste o mixer do OBS.

## Atalhos

| Tecla ou gesto | Ação |
| --- | --- |
| **A** | Abrir imagem e som |
| **F11** ou duplo clique | Alternar tela cheia |
| **Esc** | Sair da tela cheia ou fechar o painel |
| **↑ / ↓** ou roda do mouse | Alterar o volume em 5 pontos |
| **M** | Silenciar ou reativar o áudio |
| **T** | Manter a janela no topo |
| **R** | Reconectar a placa |
| **Botão direito** | Escolher entrada, resolução e formato |

## Compatibilidade

- Windows x64 com DirectShow e WASAPI. A captura de áudio por aplicativo depende do suporte do Windows e do OBS.
- A entrada de vídeo padrão é **USB Video**. O programa procura **USB Digital Audio** para o som. Se a sua placa usar outro nome de áudio, esta versão pode mostrar vídeo sem som.
- Os canais de entrada são combinados em mono e reproduzidos igualmente à esquerda e à direita na saída padrão do Windows. Depois de trocar a saída, pressione **R**.
- O menu mostra os formatos anunciados pela placa. A taxa real depende do dispositivo, do sinal e da conexão USB.

## Compilar

Com LLVM-MinGW x64 no PATH, execute `build.cmd` na raiz do repositório. O script usa `windres` e `g++` e gera `build\LumaDeck.exe`. O código é C++17 e usa as APIs nativas do Windows.
