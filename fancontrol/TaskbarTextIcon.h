#pragma once

#include "systemtraysdk.h"
#include "DynamicIcon.h"
#include <crtdbg.h>


class CTaskbarTextIcon
{
	private:

		CDynamicIcon *m_pDicon;
		int m_iconColor;
		int m_iconFont;
		TCHAR m_tooltip[sizeof(NOTIFYICONDATA::szTip) / sizeof(TCHAR)];
		bool m_iconUpdatePending = false;
		bool m_tooltipUpdatePending = false;

		void _ballondicon(LPCTSTR szText,LPCTSTR szTitle,DWORD dwIcon,UINT uTimeout) 
			{
			if(m_pDicon) m_pSystray->ShowBalloon(szText, szTitle, dwIcon, uTimeout);
			};

		void _createsystray
		(
			HINSTANCE hInst,
			HWND hWnd,
			UINT uCallbackMessage,
			UINT uID,
			LPCTSTR aTooltipC
		 ) 
			{
			if(m_pSystray) delete m_pSystray;
			m_pSystray = new CSystemTray();
			m_pSystray->Create
						(
						hInst,
						hWnd, 
						uCallbackMessage,
						aTooltipC,   // tooltip
						m_pDicon->GetHIcon(),
						0
						);  
			};


	protected:

		static const int LINESLEN = 4;
		CSystemTray *m_pSystray;
		char m_line1[LINESLEN],m_line2[LINESLEN];
		//TODO: implement set/get/use
		COLORREF m_TextColor, m_BgColor;
		bool m_BgTransparent;

		void _setlines(const char* line1,const char* line2) 
		{
        strncpy_s(m_line1,sizeof(m_line1),line1,3);
        strncpy_s(m_line2,sizeof(m_line2),line2,3);
        m_line1[LINESLEN-1] = 0;
        m_line2[LINESLEN-1] = 0;
		};

	public:

    CTaskbarTextIcon
		(
		HINSTANCE hInst,
		HWND hWnd,
		UINT uCallbackMessage,
		UINT uID,
		const char * line1 = 0, //can be 3 chars
		const char * line2 = 0, //can be 3 chars
		int iFarbeIconC = 0,
		int iFontIconC = 11,
		LPCTSTR aTooltipC = _T("")
        ) 
		: 
        m_pSystray(NULL),
        m_pDicon(NULL),
        m_iconColor(iFarbeIconC),
        m_iconFont(iFontIconC),
        m_TextColor(RGB(0,0,0)),
        m_BgColor(RGB(255,0,0)),
        m_BgTransparent(false)        
			{
			_setlines(line1,line2);
			m_pDicon = new CDynamicIcon(m_line1, m_line2, m_iconColor, m_iconFont);
			_tcsncpy_s(m_tooltip, _countof(m_tooltip), aTooltipC, _TRUNCATE);
			_createsystray(hInst, hWnd, uCallbackMessage, uID, m_tooltip);
			};

    ~CTaskbarTextIcon(void)
		{
        if(m_pSystray)delete m_pSystray;
        if(m_pDicon)delete m_pDicon;
		};

    void ChangeText
		(
		const char * line1, 
		const char * line2 = 0, 
		const int iFarbeIconC = 0,
		const int iFontIconC = 9,
		LPCTSTR aTooltipC =_T("/0")
		) 
			{
			// Compare only the three characters that are actually rendered.
			if (strncmp(m_line1, line1, LINESLEN - 1) != 0 ||
				strncmp(m_line2, line2, LINESLEN - 1) != 0 ||
				m_iconColor != iFarbeIconC || m_iconFont != iFontIconC) {
				_setlines(line1, line2);
				auto* next = new CDynamicIcon(m_line1, m_line2, iFarbeIconC, iFontIconC);
				delete m_pDicon;
				m_pDicon = next;
				m_iconColor = iFarbeIconC;
				m_iconFont = iFontIconC;
				m_iconUpdatePending = true;
			}
			if (m_iconUpdatePending)
				m_iconUpdatePending = !m_pSystray->SetIcon(m_pDicon->GetHIcon());

			if (_tcsncmp(m_tooltip, aTooltipC, _countof(m_tooltip) - 1) != 0) {
				_tcsncpy_s(m_tooltip, _countof(m_tooltip), aTooltipC, _TRUNCATE);
				m_tooltipUpdatePending = true;
			}
			if (m_tooltipUpdatePending)
				m_tooltipUpdatePending = !m_pSystray->SetTooltipText(m_tooltip);
			}

    void DiShowballon
		(
		LPCTSTR szText    ,
		LPCTSTR szTitle   ,
		DWORD dwIcon      ,
		UINT uTimeout
		) 
			{
		_ballondicon( szText, szTitle, dwIcon, uTimeout); 
			}



};
