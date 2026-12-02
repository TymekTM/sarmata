" Vim filetype plugin
" Language: Sarmata

if exists('b:did_ftplugin')
  finish
endif
let b:did_ftplugin = 1

" Przypis do końca wiersza; «gc» w Neovimie zakomentowuje nim wiersze.
setlocal commentstring=Przypis:\ %s
setlocal expandtab shiftwidth=4 softtabstop=4

let b:undo_ftplugin = 'setlocal commentstring< expandtab< shiftwidth< softtabstop<'
