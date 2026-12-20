![LumaDeck — Monitor de captura para Windows](assets/banner.svg)

<p align="center"><a href="https://github.com/gorigamia/LumaDeck/releases/latest/download/LumaDeck-Windows-x64.zip"><strong>Baixar para Windows x64</strong></a> · <a href="#como-usar-com-o-obs-studio">Configurar o OBS</a> · <a href="#atalhos">Atalhos</a></p>

O **LumaDeck** mostra o vídeo do seu console ou de outro PC em uma janela que pode ocupar a tela inteira. Ajuste a imagem enquanto joga e envie ao OBS apenas o vídeo e o áudio do aplicativo.

## Primeiros passos

1. Conecte a saída HDMI do console à placa de captura e conecte a placa ao PC conforme o manual do fabricante.
2. Extraia o ZIP e abra **LumaDeck.exe**. A versão portátil dispensa instalação.
3. Se a imagem não aparecer, feche outros programas que estejam usando a placa. Clique com o botão direito, escolha **Entrada de vídeo** e pressione **R** para reconectar.
4. Em **Entrada de áudio**, escolha o áudio da placa. Para usar uma placa sem som, escolha **Sem áudio**.
5. Pressione **A** para ajustar brilho, contraste, saturação, nitidez e volume. Use **Restaurar padrões** para voltar à imagem original.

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

## Compatibilidade na versão 1.1.0

O LumaDeck usa as entradas que o driver disponibiliza ao Windows. Procure a placa em **Entrada de vídeo** e a fonte sonora em **Entrada de áudio**. As duas listas são independentes. O programa guarda as escolhas no PC. Ao trocar de placa, confira o áudio de novo.

| Situação | Como usar |
| --- | --- |
| Placa USB genérica | A entrada USB Video pode abrir ao iniciar. Se houver uma única entrada USB Digital Audio, o modo automático usa essa entrada. |
| Outras placas USB ou PCIe | Instale o driver do fabricante. A placa precisa expor uma entrada DirectShow. Escolha-a pelo botão direito e selecione a entrada de áudio do Windows. |
| Várias placas de mesmo nome | Use os números no menu para identificar cada uma. A preferência salva usa o identificador do dispositivo. |
| Pouca largura de banda ou travamentos | Experimente 720p ou 640 × 480 e MJPG, se disponíveis. Teste também outra porta USB. |
| Placa com muitos modos | O menu agrupa listas longas por resolução. VI2 identifica a variante VideoInfo2 do driver. A taxa exibida é a anunciada, não uma medição. |
| Tela preta ou uso alto de CPU | Marque **Preferir vídeo direto**. O vídeo passa pelo DirectShow sem os quatro filtros de imagem. Volume e mono continuam disponíveis. |

Se a montagem do vídeo com filtros falhar, o programa tenta o modo direto. Se o modo escolhido falhar, tenta o padrão do driver. O título indica **Vídeo direto** quando os filtros estão inativos.

O áudio usa WASAPI em modo compartilhado. O programa aceita PCM de 16, 24 e 32 bits e ponto flutuante de 32 bits. A mistura mono é enviada igualmente aos dois canais da saída padrão. Depois de mudar a saída do Windows, pressione **R**.

### O que foi testado

- **Placa física USB Video** com áudio USB Digital Audio. Imagem e áudio em MJPG 1920 × 1080 e 640 × 480 com filtros, e YUY2 640 × 480 em modo direto.
- **Testes simulados** de leitura de formatos VideoInfo e VideoInfo2, incluindo NV12 e P010, 59,94 e 120 fps, e conversão de amostras de áudio.
- **Limites**. A leitura de um formato anunciado não garante a reprodução. Não houve teste físico com placas PCIe, 4K, HDR ou altas taxas de atualização. Não há processamento HDR dedicado, integração com SDKs proprietários ou captura de áudio embutido se o driver não expuser uma entrada WASAPI.

## Compilar

Com LLVM-MinGW x64 no PATH, execute `build.cmd` na raiz do repositório. O script usa `windres` e `g++` e gera `build\LumaDeck.exe`. O código é C++17 e usa as APIs nativas do Windows.

Para executar os testes de formatos após compilar, use o terminal na raiz do projeto.

~~~bat
g++ -std=c++17 -static tests/media.cpp -o build/media-tests.exe -lstrmiids -luuid
build\media-tests.exe
~~~
