# Cutefish Spotlight

Pesquisa aplicativos, ajustes e arquivos no Cutefish. Também resolve contas e conversões de unidades.

O Spotlight fica na barra de menus. Super+Espaço abre e fecha o painel quando a sessão oferece o serviço `org.cutefish.Shortcuts1`. Sem esse serviço, o ícone da barra continua abrindo o painel. A primeira execução entra na barra e fica oculta; `--toggle`, um segundo lançamento ou o atalho mostram o painel.

Não substitui o compositor. Instala ao lado do Cutefish que já está na máquina.

## Debian

Pacote para o Cutefish oficial (Debian):

```sh
sudo apt install ./cutefish-spotlight_1.0.0_amd64.deb
```

O pacote pede `cutefish-toolkit`, `cutefish-settings` e `xdg-utils`.

## Arch Linux

Pacote para o Cutefish em Arch Linux:

```sh
sudo pacman -U cutefish-spotlight-1.0.0-1-x86_64.pkg.tar.zst
```

O pacote pede `xdg-utils`. O toolkit e o `cutefish-settings` precisam já estar em `/usr`, como nesta instalação Arch do Cutefish, em que esses dois foram compilados do código e não entram como pacotes do pacman. O `arch/PKGBUILD` gera o mesmo programa a partir da tag `v1.0.0`.

## O que entra na pesquisa

- Aplicativos do menu, e pacotes `.app` em `~/Applications` e `/Applications`
- Ajustes do Cutefish, abertos com `cutefish-settings -m`
- Arquivos da pasta pessoal, até quatro níveis e 20 mil nomes
- Contas (`2+2`, `6×7`, `2,5*2`) e conversões (`10 km em mi`, `100 c to f`, `1 gb to mb`)

Enter abre o item escolhido. Numa conta ou conversão, Enter copia o resultado. Escape fecha o painel.

## English

Cutefish Spotlight searches applications, settings and home files, and answers arithmetic and unit conversions. The menu-bar icon always opens it. Super+Space is registered when `org.cutefish.Shortcuts1` is available. The package does not replace `cutefish-compositor`.
