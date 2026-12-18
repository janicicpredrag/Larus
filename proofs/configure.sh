#!/bin/sh
cp -f _RocqProject.in _RocqProject
find . -name "*.v" >> _RocqProject
rocq makefile -f _RocqProject -o Makefile
rm -f .rocqdeps.d .coqdeps.d
