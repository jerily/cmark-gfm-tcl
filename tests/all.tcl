package require tcltest 2

if {[llength $argv] && ![string match -* [lindex $argv 0]]} {
    set auto_path [linsert $auto_path 0 [file normalize [lindex $argv 0]]]
    set argv [lrange $argv 1 end]
}
package require cmark_gfm 0.1.2
::tcltest::configure {*}$argv -singleproc true -testdir [file dirname [info script]]
exit [::tcltest::runAllTests]
