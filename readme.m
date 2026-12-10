- testar conexão do celular com a esp32
- verificar se vale a pena conectar em 2 celulares ou apenas em 1
- configurar a raveninha saindo da tela
- configurar para brincar quando balançar o chaveiro
- configurar para dormir se ficar muito tempo parado
- randomizar parado e sentado
- colocar para espriguiçar sempre que dormir
- acordar quando balançar
- deixar o together como easter egg de alguns dias juntos


Precisa configurar o Arduino IDE e a biblioteca da TFT_eSPI
    arquivo User_Setup_Keychain e User_Setup_Select

Baixar bibliotecas TFT_eSPI e NimBLE-Arduino

Arduino IDE -> Tools
    - USB CDC ON BOOT: enable
    - Flash Mode: QIO 80MHz
    - Flash Size; 16MB (128Mb)
    - Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS)
    - PSRAM: QSPI PSRAM
