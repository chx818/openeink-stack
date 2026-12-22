"""Exercise the actual admin page against a disposable Flask/SQLite instance."""
from threading import Thread
from playwright.sync_api import sync_playwright, expect
from werkzeug.serving import make_server
from test_fields import FieldTests


def check():
    case=FieldTests()
    case.setUp()
    try:
        with make_server('127.0.0.1',0,case.client.application) as http:
            Thread(target=http.serve_forever,daemon=True).start()
            try:
                with sync_playwright() as p, p.chromium.launch(channel='chrome') as browser:
                    page=browser.new_page()
                    errors=[]
                    page.on('pageerror',lambda e:errors.append(str(e)))
                    page.set_default_timeout(5000)
                    page.goto(f'http://127.0.0.1:{http.server_port}/manage#field-admin')
                    page.fill('#token',case.muse)
                    page.click('#fields-read')
                    status=page.locator('#fields-message')
                    expect(status).to_contain_text('0 个字段')
                    page.click('#field-edit summary')
                    for k,v in dict(id='study_next',purpose='下一项任务',group='study',value='复习').items():
                        page.fill('#f-'+k,v)
                    page.click('#field-define')
                    expect(status).to_contain_text('1 个字段')
                    assert case.sync('home-m3',[case.slot('study_next',limit=48,value='复习')]).status_code==200
                    page.click('#fields-read')
                    expect(page.locator('#fields-table')).to_contain_text('48 px')
                    value=page.get_by_label('study_next',exact=True)
                    value.fill('复习数学')
                    page.click('#fields-patch')
                    expect(status).to_contain_text('超宽 16 px')
                    assert case.catalog()['study_next']['value']=='复习'
                    assert case.write({'study_next':'新值'}).status_code==200
                    value.fill('草稿')
                    page.click('#fields-patch')
                    expect(status).to_contain_text('字段已有新内容（study_next）')
                    expect(value).to_have_value('草稿')
                    assert case.catalog()['study_next']['value']=='新值'
                    page.click('#fields-read')
                    expect(value).to_have_value('新值')
                    value.fill('数学')
                    page.click('#fields-patch')
                    expect(page.locator('#fields-table')).to_contain_text('v3')
                    expect(status).to_contain_text('1 块屏待确认')
                    assert case.catalog()['study_next']['value']=='数学'
                    page.click('#fields-table button')
                    expect(page.locator('#f-group')).to_have_value('study')
                    expect(page.locator('#field-delete')).to_be_visible()
                    page.select_option('#f-write','0')
                    page.click('#field-define')
                    expect(value).to_be_disabled()
                    page.on('dialog',lambda d:d.accept())
                    page.click('#fields-table button')
                    page.click('#field-delete')
                    expect(status).to_contain_text('field still subscribed')
                    assert case.request('GET','/v1/fields/study_next',case.muse).status_code==200
                    page.click('#field-reset')
                    expect(page.locator('#field-delete')).to_be_hidden()
                    page.fill('#f-id','temp_unused')
                    page.fill('#f-purpose','临时字段')
                    page.click('#field-define')
                    expect(status).to_contain_text('2 个字段')
                    page.locator('#fields-table button').last.click()
                    page.click('#field-delete')
                    expect(status).to_contain_text('1 个字段')
                    assert 'temp_unused' not in case.catalog()
                    page.fill('#token','')
                    expect(value).to_have_count(0)
                    assert not errors,errors
                    print('PASS field admin, subscription, width, edit, confirmation and reset')
            finally:
                http.shutdown()
    finally:
        case.doCleanups()

if __name__=='__main__':
    check()
