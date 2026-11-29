import gui

# a popup menu entry whose action is an array opens a submenu (mouse, then keyboard)
let acted = []
func entries():
    return [["Programs", [["Terminal", a => acted.append("term")], ["Notes", a => acted.append("notes")]]], "-", ["Quit", a => acted.append("quit")]]
let app = gui.App(300, 200)
app.context_menu(20, 20, entries())
print(app.ctx != nil, app.ctx.child == nil)
# the submenu entry is the first row: a click opens the submenu to the right of it
app.click(app.ctx.x + 10, app.ctx.y + 5)
print(app.ctx != nil, app.ctx.child != nil, app.ctx.child.x > app.ctx.x)
# a click on the submenu's second entry runs it and closes the whole chain
app.click(app.ctx.child.x + 10, app.ctx.child.y + 2 + 12 + 5)
print(acted, app.ctx == nil)
# a click outside both menus closes them
app.context_menu(20, 20, entries())
app.click(app.ctx.x + 10, app.ctx.y + 5)
app.click(280, 190)
print(app.ctx == nil, acted)
# keyboard: Down selects "Programs", Right opens it, Down moves in it, Left goes back, Right again, Enter runs the entry
app.context_menu(20, 20, entries())
app.dispatch(gui.key("Down"))
app.dispatch(gui.key("Right"))
print(app.ctx.child != nil, app.ctx.child.sel)
app.dispatch(gui.key("Down"))
print(app.ctx.child.sel)
app.dispatch(gui.key("Left"))
print(app.ctx != nil, app.ctx.child == nil)
app.dispatch(gui.key("Right"))
app.dispatch(gui.key("Enter"))
print(acted, app.ctx == nil)
# Escape closes only the innermost menu
app.context_menu(20, 20, entries())
app.dispatch(gui.key("Down"))
app.dispatch(gui.key("Right"))
app.dispatch(gui.key("Escape"))
print(app.ctx != nil, app.ctx.child == nil)
app.dispatch(gui.key("Escape"))
print(app.ctx == nil)
